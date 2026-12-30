#include "stdafx.h"

#include "UI/Dialogs/JewelBankWindow.h"

#include "Engine/Object/ZzzCharacter.h"
#include "Network/Server/WSclient.h"
#include "UI/Chat/IncomingFilters.h"
#include "UI/RmlBridge/RmlDraggable.h"
#include "UI/RmlBridge/RmlThemedView.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>

#include <array>
#include <cctype>
#include <map>
#include <string>
#include <string_view>

namespace UI::JewelBank
{
namespace
{
// As 10 joias do banco, na ordem do servidor (JewelTypes.All).
constexpr std::array<const char*, 10> JewelKeys = {"bless", "soul",    "chaos",   "life",   "creation",
                                                    "guardian", "gemstone", "harmony", "lower", "higher"};

struct Model
{
    int page = 1;
};

std::map<std::string, long long> g_balances;
std::string g_message;
bool g_messageIsError = false;
int g_page = 1;
bool g_windowOpen = false;
bool g_initialized = false;
bool g_buttonVisible = false;
int g_requestCounter = 0;

void RefreshDocument();
void OnClick(const std::string& id);

UI::RmlBridge::ThemedView<Model> g_view{
    "banco_joias",
    [](Rml::DataModelConstructor& constructor, Model& model)
    {
        constructor.Bind("page", &model.page);
        constructor.BindEventCallback("jb_click",
                                      [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                                      {
                                          if (!args.empty())
                                          {
                                              OnClick(args[0].Get<std::string>(std::string()));
                                          }
                                      });
    },
    {{"Data/Interface/RmlUi/banco_joias.rml"}, {"Data/Interface/RmlUi/banco_joias_botao.rml"}},
    {.afterBuild = []
     {
         if (Rml::ElementDocument* document = g_view.Document(0))
         {
             if (Rml::Element* panel = document->GetElementById("janela-banco-joias"))
             {
                 UI::RmlBridge::MakeDraggable(document->GetElementById("titulo-barra"), panel, nullptr,
                                              [panel] { UI::RmlBridge::KeepInsideWindow(panel); });
             }
         }
         RefreshDocument();
     }}};

std::string NextRequestId()
{
    return " #jb" + std::to_string(++g_requestCounter);
}

// Manda uma linha de chat do mesmo jeito que a caixa de chat manda; o
// servidor trata "/joias ..." como comando.
void SendCommand(const std::string& command)
{
    if (Hero == nullptr || SocketClient == nullptr || SocketClient->ToGameServer() == nullptr)
    {
        return;
    }
    const std::wstring wide(command.begin(), command.end());
    SocketClient->ToGameServer()->SendPublicChatMessage(MU_C16(Hero->ID), MU_C16(wide.c_str()));
}

void SetMessage(std::string message, bool isError)
{
    g_message = std::move(message);
    g_messageIsError = isError;
    RefreshDocument();
}

void RefreshDocument()
{
    Rml::ElementDocument* document = g_view.Document(0);
    if (document == nullptr)
    {
        return;
    }
    for (const char* key : JewelKeys)
    {
        if (Rml::Element* saldo = document->GetElementById(std::string("saldo-") + key))
        {
            saldo->SetInnerRML(std::to_string(g_balances[key]));
        }
    }
    if (Rml::Element* page1 = document->GetElementById("pagina-1"))
    {
        page1->SetClass("oculta", g_page != 1);
    }
    if (Rml::Element* page2 = document->GetElementById("pagina-2"))
    {
        page2->SetClass("oculta", g_page != 2);
    }
    if (Rml::Element* next = document->GetElementById("botao-pagina-seguinte"))
    {
        next->SetClass("oculta", g_page != 1);
    }
    if (Rml::Element* previous = document->GetElementById("botao-pagina-anterior"))
    {
        previous->SetClass("oculta", g_page != 2);
    }
    if (g_view.GetModel().page != g_page)
    {
        g_view.GetModel().page = g_page;
        g_view.MarkDirty("page");
    }
    if (Rml::Element* message = document->GetElementById("mensagem"))
    {
        message->SetInnerRML(g_message);
        message->SetClass("erro", g_messageIsError);
        message->SetClass("sucesso", !g_messageIsError && !g_message.empty());
    }
    if (g_windowOpen)
    {
        document->Show();
    }
    if (g_buttonVisible)
    {
        if (Rml::ElementDocument* button = g_view.Document(1))
        {
            button->Show();
        }
    }
}

void ShowWindow()
{
    g_windowOpen = true;
    g_view.Ensure();
    RefreshDocument();
    if (Rml::ElementDocument* document = g_view.Document(0))
    {
        document->Show();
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

// tirar-<qtd>-<joia>, tirar-tudo-<joia>, pack<tam>-<joia>, guardar-<joia>
bool JewelAction(const std::string& id)
{
    for (const char* key : JewelKeys)
    {
        const std::string jewel = key;
        if (id == "guardar-" + jewel)
        {
            SendCommand("/joias guardar " + jewel + NextRequestId());
            return true;
        }
        if (id == "tirar-tudo-" + jewel)
        {
            const long long balance = g_balances[jewel];
            if (balance <= 0)
            {
                SetMessage("Sem saldo dessa joia no banco.", true);
                return true;
            }
            SendCommand("/joias tirar " + jewel + " " + std::to_string(balance) + " unidade" + NextRequestId());
            return true;
        }
        for (const char* quantity : {"1", "10", "20", "30"})
        {
            if (id == "tirar-" + std::string(quantity) + "-" + jewel)
            {
                SendCommand("/joias tirar " + jewel + " " + quantity + " unidade" + NextRequestId());
                return true;
            }
        }
        for (const char* pack : {"pack10", "pack20", "pack30"})
        {
            if (id == std::string(pack) + "-" + jewel)
            {
                SendCommand("/joias tirar " + jewel + " 1 " + pack + NextRequestId());
                return true;
            }
        }
    }
    return false;
}

void OnClick(const std::string& id)
{
    if (id == "abrir")
    {
        ShowWindow();
        SendCommand("/joias" + NextRequestId());
    }
    else if (id == "botao-fechar")
    {
        HideWindow();
    }
    else if (id == "botao-pagina-seguinte")
    {
        g_page = 2;
        RefreshDocument();
    }
    else if (id == "botao-pagina-anterior")
    {
        g_page = 1;
        RefreshDocument();
    }
    else if (id == "botao-guardar-tudo")
    {
        SendCommand("/joias guardar tudo" + NextRequestId());
    }
    else if (id == "botao-atualizar")
    {
        SendCommand("/joias saldo" + NextRequestId());
    }
    else
    {
        JewelAction(id);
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

void ParseBalances(std::string_view line)
{
    // "[JB1] saldo bless=10 soul=0 chaos=3"
    size_t at = line.find("saldo");
    at = at == std::string_view::npos ? 0 : at + 5;
    while (at < line.size())
    {
        while (at < line.size() && std::isspace(static_cast<unsigned char>(line[at])))
        {
            ++at;
        }
        const size_t equals = line.find('=', at);
        if (equals == std::string_view::npos)
        {
            return;
        }
        const std::string key(line.substr(at, equals - at));
        size_t end = equals + 1;
        while (end < line.size() && (std::isdigit(static_cast<unsigned char>(line[end])) || line[end] == '-'))
        {
            ++end;
        }
        try
        {
            g_balances[key] = std::stoll(std::string(line.substr(equals + 1, end - equals - 1)));
        }
        catch (...)
        {
        }
        at = end;
    }
    RefreshDocument();
}

std::string ErrorText(std::string_view code)
{
    if (code == "sem_saldo")
    {
        return "Saldo insuficiente no banco.";
    }
    if (code == "sem_espaco")
    {
        return "Inventario sem espaco livre.";
    }
    if (code == "sem_joia")
    {
        return "Nenhuma joia encontrada no inventario.";
    }
    if (code == "ocupado")
    {
        return "Banco ocupado, feche troca/loja/NPC e tente de novo.";
    }
    return "Nao foi possivel completar a operacao.";
}

// Linhas [JB1] do servidor: trata e esconde do chat.
bool HandleServerLine(UI::Chat::IncomingMessage& message)
{
    const std::string line = Narrow(message.text);
    // Eco do proprio comando no chat publico: esconde so o nosso /joias.
    if (line.starts_with("/joias") && Hero != nullptr && message.sender == Hero->ID)
    {
        return false;
    }
    if (!line.starts_with("[JB1]"))
    {
        // Pedaco de saldo sem prefixo (linha quebrada): "harmony=0 ..." nao
        // pode vazar no chat; aproveita e atualiza o saldo.
        int known = 0;
        for (const char* key : JewelKeys)
        {
            if (line.find(std::string(key) + "=") != std::string::npos)
            {
                ++known;
            }
        }
        if (known >= 2)
        {
            ParseBalances(line);
            return false;
        }
        return true;
    }
    if (line.starts_with("[JB1] abrir"))
    {
        ShowWindow();
    }
    else if (line.starts_with("[JB1] saldo"))
    {
        ParseBalances(line);
    }
    else if (line.starts_with("[JB1] ok"))
    {
        SetMessage("Pronto!", false);
    }
    else if (line.starts_with("[JB1] erro"))
    {
        std::string code = line.substr(11);
        const size_t space = code.find(' ');
        if (space != std::string::npos)
        {
            code = code.substr(0, space);
        }
        SetMessage(ErrorText(code), true);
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
    g_buttonVisible = true;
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
} // namespace UI::JewelBank
