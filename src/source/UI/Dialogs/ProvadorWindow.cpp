#include "stdafx.h"

#include "UI/Dialogs/ProvadorWindow.h"

#include "Character/CharacterManager.h"
#include "Data/GameData/ItemData/ItemDatabase.h"
#include "Data/GameData/ItemData/ItemModelSlots.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInventory.h"
#include "UI/Inventory/ItemCameraTarget.h"
#include "UI/RmlBridge/RmlDraggable.h"
#include "UI/RmlBridge/RmlThemedView.h"
#include "UI/Social/PhotoViewer.h"
#include "UI/Social/PhotoViewerControl.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Input.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <memory>
#include <string>
#include <vector>

namespace UI::Provador
{
namespace
{
// Quantos itens a lista mostra por pagina.
constexpr int PageSize = 12;
// Niveis de brilho do provador, na ordem dos botoes.
constexpr std::array<int, 6> Levels = {0, 7, 9, 11, 13, 15};

// Filtros de tipo, na ordem dos botoes: todos, armas, escudos, elmos,
// armaduras, calcas, luvas, botas e asas.
enum class TypeFilter
{
    All,
    Weapons,
    Shields,
    Helms,
    Armors,
    Pants,
    Gloves,
    Boots,
    Wings,
};

struct Model
{
    std::string busca;
};

// Um item provado por slot visual: tipo do item, nivel e excelente.
// -1 = slot como esta no personagem real.
struct TriedItem
{
    int itemType = -1;
};

std::unique_ptr<CUIPhotoViewer> g_photo;
UI::Social::PhotoViewerControl g_photoControl;
bool g_windowOpen = false;
bool g_buttonVisible = false;
bool g_photoReady = false;
bool g_autoRotate = true;
bool g_excellent = false;
int g_level = 13;
int g_classFilter = -1; // -1 = todas; 0..6 = classe base
TypeFilter g_typeFilter = TypeFilter::All;
int g_page = 0;
std::string g_search;
// Slots visuais: 0 mao direita, 1 mao esquerda, 2 elmo, 3 armadura,
// 4 calca, 5 luvas, 6 botas, 7 asa (mesma ordem do ItemSlot).
std::array<TriedItem, 8> g_tried;
std::vector<int> g_filtered;
std::array<int, PageSize> g_pageItems = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
std::array<std::unique_ptr<UI::Items::ItemCameraTarget>, PageSize> g_iconTargets;
int g_selectedItem = -1;

void RefreshDocument();
void OnClick(const std::string& id);
void HideWindow();
void ApplyTriedVisual();

UI::RmlBridge::ThemedView<Model> g_view{
    "provador",
    [](Rml::DataModelConstructor& constructor, Model& model)
    {
        constructor.Bind("busca", &model.busca);
        constructor.BindEventCallback("pv_click",
                                      [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                                      {
                                          if (!args.empty())
                                          {
                                              OnClick(args[0].Get<std::string>(std::string()));
                                          }
                                      });
        constructor.BindEventCallback("pv_key",
                                      [](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList&)
                                      {
                                          if (event.GetParameter<int>("key_identifier", 0) ==
                                              static_cast<int>(Rml::Input::KI_ESCAPE))
                                          {
                                              event.StopPropagation();
                                              HideWindow();
                                          }
                                      });
    },
    {{"Data/Interface/RmlUi/provador.rml"}, {"Data/Interface/RmlUi/provador_botao.rml"}},
    {.afterBuild = []
     {
         if (Rml::ElementDocument* document = g_view.Document(0))
         {
             if (Rml::Element* panel = document->GetElementById("janela-provador"))
             {
                 UI::RmlBridge::MakeDraggable(document->GetElementById("titulo-barra"), panel, nullptr,
                                              [panel] { UI::RmlBridge::KeepInsideWindow(panel); });
             }
             if (g_photo != nullptr)
             {
                 g_photoControl.Attach(document, *g_photo);
             }
         }
         RefreshDocument();
     },
     .beforeUnload = [] { g_photoControl.Detach(); }}};

std::string Narrow(const std::wstring& text)
{
    std::string result;
    result.reserve(text.size());
    for (const wchar_t character : text)
    {
        result.push_back(character < 128 ? static_cast<char>(character) : '?');
    }
    return result;
}

std::string Lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string EscapeRml(const std::string& text)
{
    std::string result;
    for (const char c : text)
    {
        if (c == '&')
        {
            result += "&amp;";
        }
        else if (c == '<')
        {
            result += "&lt;";
        }
        else if (c == '>')
        {
            result += "&gt;";
        }
        else
        {
            result.push_back(c);
        }
    }
    return result;
}

bool MatchesType(const Data::Items::ItemDefinition& definition)
{
    using Data::Items::ItemSlot;
    switch (g_typeFilter)
    {
    case TypeFilter::All:
        return definition.slot != ItemSlot::None && definition.slot != ItemSlot::Pet &&
               definition.slot != ItemSlot::Pendant && definition.slot != ItemSlot::Ring;
    case TypeFilter::Weapons:
        return (definition.slot == ItemSlot::MainHand || definition.slot == ItemSlot::OffHand) &&
               definition.weaponKind != Data::Items::WeaponKind::Shield;
    case TypeFilter::Shields:
        return definition.weaponKind == Data::Items::WeaponKind::Shield;
    case TypeFilter::Helms:
        return definition.slot == ItemSlot::Helm;
    case TypeFilter::Armors:
        return definition.slot == ItemSlot::Armor;
    case TypeFilter::Pants:
        return definition.slot == ItemSlot::Pants;
    case TypeFilter::Gloves:
        return definition.slot == ItemSlot::Gloves;
    case TypeFilter::Boots:
        return definition.slot == ItemSlot::Boots;
    case TypeFilter::Wings:
        return definition.slot == ItemSlot::Wings;
    }
    return false;
}

void RebuildFilter()
{
    g_filtered.clear();
    const std::string needle = Lower(g_search);
    auto& database = Data::Items::ItemDatabase::GetInstance();
    for (int itemType = 0; itemType < MAX_ITEM; ++itemType)
    {
        const Data::Items::ItemDefinition* definition = database.Find(itemType);
        if (definition == nullptr || !MatchesType(*definition))
        {
            continue;
        }
        if (g_classFilter >= 0 && g_classFilter < MAX_CLASS &&
            definition->classRequirements[static_cast<size_t>(g_classFilter)] == 0)
        {
            continue;
        }
        if (!needle.empty() && Lower(Narrow(definition->name)).find(needle) == std::string::npos)
        {
            continue;
        }
        g_filtered.push_back(itemType);
    }
    const int pages = std::max(1, (static_cast<int>(g_filtered.size()) + PageSize - 1) / PageSize);
    g_page = std::clamp(g_page, 0, pages - 1);
}

void SetText(Rml::ElementDocument* document, const char* id, const std::string& text)
{
    if (Rml::Element* element = document->GetElementById(id))
    {
        element->SetInnerRML(EscapeRml(text));
    }
}

void SetActive(Rml::ElementDocument* document, const std::string& id, bool active)
{
    if (Rml::Element* element = document->GetElementById(id))
    {
        element->SetClass("ativo", active);
    }
}

const char* SlotLabel(Data::Items::ItemSlot slot)
{
    using Data::Items::ItemSlot;
    switch (slot)
    {
    case ItemSlot::MainHand: return "Arma";
    case ItemSlot::OffHand: return "Escudo / arma";
    case ItemSlot::Helm: return "Elmo";
    case ItemSlot::Armor: return "Armadura";
    case ItemSlot::Pants: return "Calca";
    case ItemSlot::Gloves: return "Luvas";
    case ItemSlot::Boots: return "Botas";
    case ItemSlot::Wings: return "Asa";
    default: return "Item";
    }
}

void EnsureIconTargets()
{
    for (int index = 0; index < PageSize; ++index)
    {
        if (g_iconTargets[static_cast<size_t>(index)] == nullptr)
        {
            g_iconTargets[static_cast<size_t>(index)] =
                std::make_unique<UI::Items::ItemCameraTarget>(
                    [index](const Rml::Vector2f& offset, const Rml::Vector2f& size)
                    {
                        const int itemType = g_pageItems[static_cast<size_t>(index)];
                        if (itemType >= 0)
                        {
                            RenderItem3D(offset.x, offset.y, size.x, size.y, itemType, g_level,
                                         g_excellent ? 0x3F : 0, 0, false);
                        }
                    });
        }
    }
}

void SyncIconTargets()
{
    EnsureIconTargets();
    Rml::ElementDocument* document = g_view.Document(0);
    for (int index = 0; index < PageSize; ++index)
    {
        Rml::Element* icon = document != nullptr
                                 ? document->GetElementById("item-icone-" + std::to_string(index))
                                 : nullptr;
        g_iconTargets[static_cast<size_t>(index)]->Sync(
            icon, g_windowOpen && g_pageItems[static_cast<size_t>(index)] >= 0);
    }
}

void DisableIconTargets()
{
    for (auto& target : g_iconTargets)
    {
        if (target != nullptr)
        {
            target->Disable();
        }
    }
}

void RefreshDocument()
{
    Rml::ElementDocument* document = g_view.Document(0);
    if (document == nullptr)
    {
        return;
    }
    RebuildFilter();
    auto& database = Data::Items::ItemDatabase::GetInstance();
    std::string rows;
    g_pageItems.fill(-1);
    const int first = g_page * PageSize;
    const int last = std::min(first + PageSize, static_cast<int>(g_filtered.size()));
    for (int index = first; index < last; ++index)
    {
        const int itemType = g_filtered[static_cast<size_t>(index)];
        const Data::Items::ItemDefinition* definition = database.Find(itemType);
        if (definition == nullptr)
        {
            continue;
        }
        const int card = index - first;
        g_pageItems[static_cast<size_t>(card)] = itemType;
        rows += "<button class=\"item-cartao";
        if (itemType == g_selectedItem)
        {
            rows += " selecionado";
        }
        rows += "\" data-event-click=\"pv_click('item-" + std::to_string(itemType) + "')\">";
        rows += "<img id=\"item-icone-" + std::to_string(card) + "\" class=\"item-icone\"/>";
        rows += "<span class=\"item-nome\">" + EscapeRml(Narrow(definition->name)) + "</span>";
        rows += "<span class=\"item-meta\">" + std::string(SlotLabel(definition->slot)) + " +" +
                std::to_string(g_level) + (g_excellent ? " excelente" : "") + "</span></button>";
    }
    if (rows.empty())
    {
        rows = "<div class=\"item-vazio\">Nenhum item encontrado.</div>";
    }
    if (Rml::Element* list = document->GetElementById("lista-itens"))
    {
        list->SetInnerRML(rows);
    }
    const int pages = std::max(1, (static_cast<int>(g_filtered.size()) + PageSize - 1) / PageSize);
    SetText(document, "indicador-pagina",
            "Pagina " + std::to_string(g_page + 1) + " de " + std::to_string(pages) + " (" +
                std::to_string(g_filtered.size()) + " itens)");
    if (const Data::Items::ItemDefinition* selected = database.Find(g_selectedItem))
    {
        SetText(document, "detalhe-item",
                Narrow(selected->name) + "  -  " + SlotLabel(selected->slot) + "  -  brilho +" +
                    std::to_string(g_level) + (g_excellent ? " excelente" : ""));
    }
    else
    {
        SetText(document, "detalhe-item", "Escolha um item para provar no personagem.");
    }
    int triedCount = 0;
    for (const TriedItem& tried : g_tried)
    {
        triedCount += tried.itemType >= 0 ? 1 : 0;
    }
    SetText(document, "resumo-visual",
            triedCount == 0 ? "Visual atual do personagem"
                            : std::to_string(triedCount) + (triedCount == 1 ? " peca provada" : " pecas provadas") +
                                  "  -  +" + std::to_string(g_level) + (g_excellent ? " excelente" : ""));
    for (const int level : Levels)
    {
        SetActive(document, "nivel-" + std::to_string(level), g_level == level);
    }
    SetActive(document, "botao-excelente", g_excellent);
    SetActive(document, "botao-girar", g_autoRotate);
    const std::array<const char*, 9> typeIds = {"tipo-todos", "tipo-armas", "tipo-escudos", "tipo-elmos",
                                                "tipo-armaduras", "tipo-calcas", "tipo-luvas", "tipo-botas",
                                                "tipo-asas"};
    for (size_t index = 0; index < typeIds.size(); ++index)
    {
        SetActive(document, typeIds[index], static_cast<int>(g_typeFilter) == static_cast<int>(index));
    }
    SetActive(document, "classe-todas", g_classFilter < 0);
    for (int index = 0; index < MAX_CLASS; ++index)
    {
        SetActive(document, "classe-" + std::to_string(index), g_classFilter == index);
    }
    if (g_windowOpen)
    {
        document->Show(Rml::ModalFlag::None, Rml::FocusFlag::Document);
    }
    if (g_buttonVisible)
    {
        if (Rml::ElementDocument* button = g_view.Document(1))
        {
            button->Show();
        }
    }
}

// Poe o visual provado na copia do personagem da previa. O personagem real
// nao e tocado: CopyPlayer() refaz a copia a partir dele e so a copia muda.
void ApplyTriedVisual()
{
    if (g_photo == nullptr || !g_photoReady || Hero == nullptr)
    {
        return;
    }
    g_photo->CopyPlayer();
    CHARACTER* photo = g_photo->GetPhotoChar();
    if (photo == nullptr)
    {
        return;
    }
    bool armorChanged = false;
    const auto applyPart = [&](PART_t& part, const TriedItem& tried)
    {
        if (tried.itemType < 0)
        {
            return;
        }
        part.Type = static_cast<short>(Data::Items::ToModelSlot(tried.itemType));
        part.Level = static_cast<BYTE>(g_level);
        part.ExcellentFlags = g_excellent ? static_cast<BYTE>(0x3F) : static_cast<BYTE>(0);
    };
    applyPart(photo->Weapon[0], g_tried[0]);
    applyPart(photo->Weapon[1], g_tried[1]);
    const std::array<int, 5> bodySlots = {BODYPART_HELM, BODYPART_ARMOR, BODYPART_PANTS, BODYPART_GLOVES,
                                          BODYPART_BOOTS};
    for (size_t index = 0; index < bodySlots.size(); ++index)
    {
        if (g_tried[index + 2].itemType >= 0)
        {
            armorChanged = true;
            applyPart(photo->BodyPart[bodySlots[index]], g_tried[index + 2]);
            photo->BodyPart[bodySlots[index]].m_pCloth[0] = nullptr;
            photo->BodyPart[bodySlots[index]].m_pCloth[1] = nullptr;
            photo->BodyPart[bodySlots[index]].m_byNumCloth = 0;
        }
    }
    if (armorChanged)
    {
        DeleteCloth(photo, nullptr, nullptr);
    }
    if (g_tried[7].itemType >= 0)
    {
        applyPart(photo->Wing, g_tried[7]);
        DeleteCloth(nullptr, &photo->Object, nullptr);
    }
}

void EnsurePhoto()
{
    if (g_photo == nullptr)
    {
        g_photo = std::make_unique<CUIPhotoViewer>();
    }
    if (!g_photoReady && Hero != nullptr)
    {
        g_photo->Init(0);
        g_photo->SetCanControl(true);
        g_photo->CopyPlayer();
        g_photo->SetAutoupdatePlayer(FALSE);
        g_photo->SetAnimation(AT_STAND1);
        g_photo->SetAngle(90);
        g_photoReady = true;
        if (Rml::ElementDocument* document = g_view.Document(0))
        {
            g_photoControl.Attach(document, *g_photo);
        }
    }
}

void ShowWindow()
{
    g_windowOpen = true;
    g_view.Ensure();
    EnsurePhoto();
    ApplyTriedVisual();
    RefreshDocument();
}

void HideWindow()
{
    g_windowOpen = false;
    DisableIconTargets();
    g_photoControl.Suspend();
    if (Rml::ElementDocument* document = g_view.Document(0))
    {
        document->Hide();
    }
}

void TryItem(int itemType)
{
    const Data::Items::ItemDefinition* definition = Data::Items::ItemDatabase::GetInstance().Find(itemType);
    if (definition == nullptr)
    {
        return;
    }
    const int slot = static_cast<int>(definition->slot);
    if (slot < 0 || slot >= static_cast<int>(g_tried.size()))
    {
        return;
    }
    g_tried[static_cast<size_t>(slot)].itemType = itemType;
    g_selectedItem = itemType;
    ApplyTriedVisual();
    RefreshDocument();
}

void OnClick(const std::string& id)
{
    if (id == "abrir")
    {
        ShowWindow();
    }
    else if (id == "botao-fechar")
    {
        HideWindow();
    }
    else if (id.rfind("item-", 0) == 0)
    {
        TryItem(std::stoi(id.substr(5)));
    }
    else if (id.rfind("nivel-", 0) == 0)
    {
        g_level = std::stoi(id.substr(6));
        ApplyTriedVisual();
        RefreshDocument();
    }
    else if (id == "botao-excelente")
    {
        g_excellent = !g_excellent;
        ApplyTriedVisual();
        RefreshDocument();
    }
    else if (id == "botao-girar")
    {
        g_autoRotate = !g_autoRotate;
        RefreshDocument();
    }
    else if (id == "botao-restaurar")
    {
        g_tried = {};
        g_selectedItem = -1;
        ApplyTriedVisual();
        RefreshDocument();
    }
    else if (id == "botao-zoom-mais" && g_photo != nullptr)
    {
        g_photo->SetZoom(std::min(1.1f, g_photo->GetCurrentZoom() + 0.05f));
    }
    else if (id == "botao-zoom-menos" && g_photo != nullptr)
    {
        g_photo->SetZoom(std::max(0.8f, g_photo->GetCurrentZoom() - 0.05f));
    }
    else if (id == "botao-buscar")
    {
        g_search = g_view.GetModel().busca;
        g_page = 0;
        RefreshDocument();
    }
    else if (id == "botao-pagina-seguinte")
    {
        ++g_page;
        RefreshDocument();
    }
    else if (id == "botao-pagina-anterior")
    {
        --g_page;
        RefreshDocument();
    }
    else if (id.rfind("tipo-", 0) == 0)
    {
        const std::array<const char*, 9> typeIds = {"tipo-todos", "tipo-armas", "tipo-escudos", "tipo-elmos",
                                                    "tipo-armaduras", "tipo-calcas", "tipo-luvas", "tipo-botas",
                                                    "tipo-asas"};
        for (size_t index = 0; index < typeIds.size(); ++index)
        {
            if (id == typeIds[index])
            {
                g_typeFilter = static_cast<TypeFilter>(index);
            }
        }
        g_page = 0;
        RefreshDocument();
    }
    else if (id == "classe-todas")
    {
        g_classFilter = -1;
        g_page = 0;
        RefreshDocument();
    }
    else if (id.rfind("classe-", 0) == 0)
    {
        g_classFilter = std::stoi(id.substr(7));
        g_page = 0;
        RefreshDocument();
    }
}
} // namespace

void Open()
{
    ShowWindow();
}

bool IsOpen()
{
    return g_windowOpen;
}

void Initialize()
{
    // Acesso so pelas Opcoes do sistema (Interface > Provador): sem
    // botao solto na tela, para nao duplicar nem cobrir a interface.
    g_buttonVisible = false;
    g_view.Ensure();
    RefreshDocument();
}

void Release()
{
    g_buttonVisible = false;
    HideWindow();
    if (Rml::ElementDocument* button = g_view.Document(1))
    {
        button->Hide();
    }
}

void Update()
{
    if (!g_windowOpen)
    {
        return;
    }
    EnsurePhoto();
    if (g_photo == nullptr || !g_photoReady)
    {
        return;
    }
    SyncIconTargets();
    if (g_autoRotate)
    {
        g_photo->TurnBy(0.6f);
    }
    g_photo->Update();
    g_photoControl.Sync();
}
} // namespace UI::Provador
