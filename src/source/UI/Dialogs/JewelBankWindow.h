#pragma once

// Banco de Joias do MU Antiga Forja: janela clicavel (banco_joias.rml) e
// botao "Joias" na tela. Fala com o servidor pelo comando /joias e pelo
// protocolo [JB1] nas linhas de chat do servidor, que sao interceptadas
// e escondidas do jogador (UI/Chat/IncomingFilters.h).
namespace UI::JewelBank
{
// Liga o filtro [JB1] e mostra o botao. Chamar ao carregar a interface
// da cena principal; chamar de novo nao duplica nada.
void Initialize();

// Esconde a janela e o botao ao sair da cena principal.
void Release();
} // namespace UI::JewelBank
