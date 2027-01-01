#include "stdafx.h"

#include "UI/Dialogs/TeleporteWindow.h"

#include "Engine/Object/ZzzCharacter.h"
#include "Network/Server/WSclient.h"
#include "UI/Chat/IncomingFilters.h"
#include "UI/RmlBridge/RmlDraggable.h"
#include "UI/RmlBridge/RmlThemedView.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Input.h>

#include <string>
#include <string_view>

namespace UI::Teleporte
{
namespace
{
struct Model
{
};

bool g_windowOpen = false;
bool g_initialized = false;
bool g_presented = false;
bool g_busy = false;
int g_requestCounter = 0;

void OnClick(const std::string& id);
void HideWindow();

UI::RmlBridge::ThemedView<Model> g_view{
    "teleporte",
    [](Rml::DataModelConstructor& constructor, Model&)
    {
        constructor.BindEventCallback("tp_click",
                                      [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                                      {
                                          if (!args.empty())
                                          {
                                              OnClick(args[0].Get<std::string>(std::string()));
                                          }
                                      });
        constructor.BindEventCallback("tp_key",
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
    {{"Data/Interface/RmlUi/teleporte.rml"}},
    {.afterBuild = []
     {
         if (Rml::ElementDocument* document = g_view.Document(0))
         {
             if (Rml::Element* panel = document->GetElementById("janela-teleporte"))
             {
                 UI::RmlBridge::MakeDraggable(document->GetElementById("titulo-barra"), panel, nullptr,
                                              [panel] { UI::RmlBridge::KeepInsideWindow(panel); });
             }
             if (g_windowOpen)
             {
                 document->Show(Rml::ModalFlag::None, Rml::FocusFlag::Document);
             }
         }
     }}};

// Manda uma linha de chat do mesmo jeito que a caixa de chat manda; o
// servidor trata "/teleporte ..." como comando. Devolve false se ainda nao
// ha conexao com o servidor de jogo (a apresentacao tenta de novo depois).
bool SendCommand(const std::string& command)
{
    if (Hero == nullptr || SocketClient == nullptr || SocketClient->ToGameServer() == nullptr)
    {
        return false;
    }
    const std::wstring wide(command.begin(), command.end());
    SocketClient->ToGameServer()->SendPublicChatMessage(MU_C16(Hero->ID), MU_C16(wide.c_str()));
    return true;
}

// Apresentacao do protocolo [TP1]: uma vez por entrada no mundo.
void Present()
{
    if (!g_presented && SendCommand("/teleporte cliente1"))
    {
        g_presented = true;
    }
}

void ShowWindow()
{
    g_windowOpen = true;
    g_busy = false;
    g_view.Ensure();
    if (Rml::ElementDocument* document = g_view.Document(0))
    {
        document->Show(Rml::ModalFlag::None, Rml::FocusFlag::Document);
    }
}

void HideWindow()
{
    g_windowOpen = false;
    if (Rml::ElementDocument* document = g_view.Document(0))
    {
        document->Hide();
    }
}

void OnClick(const std::string& id)
{
    if (id == "botao-fechar" || id == "botao-cancelar")
    {
        HideWindow();
        return;
    }
    // cidade-lorencia / cidade-noria / cidade-elbeland
    constexpr std::string_view prefix = "cidade-";
    if (id.starts_with(prefix) && !g_busy)
    {
        const std::string city = id.substr(prefix.size());
        if (city == "lorencia" || city == "noria" || city == "elbeland")
        {
            g_busy = true;
            HideWindow();
            SendCommand("/teleporte " + city + " #tp" + std::to_string(++g_requestCounter));
        }
    }
}

std::string Narrow(std::wstring_view text)
{
    std::string result;
    result.reserve(text.size());
    for (const wchar_t character : text)
    {
        result.push_back(character < 128 ? static_cast<char>(character) : '?');
    }
    return result;
}

// Linhas [TP1] do servidor e ecos dos nossos comandos: trata e esconde do
// chat. Todo o resto passa como sempre (inclusive o /teleporte digitado).
bool HandleServerLine(UI::Chat::IncomingMessage& message)
{
    // Se a apresentacao nao saiu ao carregar a interface (sem conexao
    // ainda), a primeira linha do servidor prova que ja estamos no mundo.
    Present();

    const std::string line = Narrow(message.text);
    if (Hero != nullptr && message.sender == Hero->ID &&
        (line.starts_with("/teleporte cliente1") ||
         (line.starts_with("/teleporte ") && line.find(" #tp") != std::string::npos)))
    {
        return false;
    }
    if (!line.starts_with("[TP1]"))
    {
        return true;
    }
    if (line.starts_with("[TP1] abrir"))
    {
        ShowWindow();
    }
    return false;
}
} // namespace

void Initialize()
{
    if (!g_initialized)
    {
        UI::Chat::AddIncomingFilter(HandleServerLine);
    }
    g_initialized = true;
    g_view.Ensure();
    Present();
}

void Release()
{
    g_presented = false;
    HideWindow();
}
} // namespace UI::Teleporte
