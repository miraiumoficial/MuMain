#pragma once

// Provador do MU Antiga Forja: janela clicavel (provador.rml) com o
// personagem atual em 3D girando (CUIPhotoViewer) e catalogo de itens do
// cliente para provar o visual por slot. E so visual: nao entrega item,
// nao equipa de verdade, nao muda status e nada vai para o servidor.
namespace UI::Provador
{
// Prepara a janela (escondida) e mostra o botao "Provador". Chamar ao
// carregar a interface da cena principal; chamar de novo nao duplica nada.
void Initialize();

// Esconde a janela e o botao ao sair da cena principal.
void Release();

// Uma vez por quadro, antes de desenhar a interface: gira o personagem,
// sincroniza a previa 3D com a janela e aplica o visual provado.
void Update();
} // namespace UI::Provador
