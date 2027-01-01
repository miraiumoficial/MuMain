#pragma once

// Caixa do NPC Teleporte do MU Antiga Forja: janela clicavel (teleporte.rml)
// no mesmo padrao do Banco de Joias. Protocolo [TP1]: ao entrar no mundo o
// cliente se apresenta com o comando escondido "/teleporte cliente1"; clicando
// no NPC Teleporte (definicao 700) o servidor responde "[TP1] abrir" so para
// quem se apresentou, e a linha e interceptada sem aparecer no chat. Cliente
// antigo nao se apresenta e continua recebendo o texto de opcoes.
namespace UI::Teleporte
{
// Liga o filtro [TP1], prepara a janela (escondida) e se apresenta ao
// servidor. Chamar ao carregar a interface da cena principal; chamar de
// novo nao duplica nada.
void Initialize();

// Esconde a janela ao sair da cena principal; a apresentacao e refeita na
// proxima entrada no mundo.
void Release();
} // namespace UI::Teleporte
