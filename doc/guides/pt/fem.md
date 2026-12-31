# FEM

## Antes de começar

Prepare um corpo sólido calculado em uma parte e atribua propriedades materiais adequadas. Escolha uma análise que corresponda ao modelo físico suportado.

## Passos

1. Abrir **Simulações** → FEM → **Crie sólido FEM** Na Árvore. Selecione a fonte Corpo e análise, em seguida, confirme com **OK**.
2. Defina suas condições: restrições mecânicas, forças ou pressão para um caso mecânico; condições térmicas suportadas para condução de calor.
3. Gere explicitamente a malha de volume. Reveja os diagnósticos de malha antes de resolver.
4. Passe o botão de análise apropriado no painel FEM: **Estática linear**, **Análise térmica em estado estacionário**, **Análise térmica-mecânica**.
5. Selecione os resultados de deslocamento, tensão ou temperatura, conforme aplicável. Inspecione a extremidade e coloque pontos de medição, compare os resultados após o refinamento da malha.

## O que verificar?

A análise mecânica é estática isotrópica linear-elástica de deslocamento pequeno. A análise térmica está estável. Expansão térmica opcional é um acoplamento de pequeno strain, o modo combinado também inclui força e pressão.

A ampliação da deformação muda o visor, não o deslocamento calculado. Animação ilustra um caso estático, não dinâmica. Contato, plasticidade, aquecimento transitório e propriedades dependentes da temperatura estão fora deste escopo.

Edite definições através de Propriedades e recalcule quando as entradas mudarem. A poupança nativa retém as definições e referências de medição de FEM. Uma malha ou um solucionador de sucesso não demonstra a precisão da engenharia.

Veja [FEM capacidades e limites](../../FEM_STATUS.md).

[Montagem FEM](assembly-fem.md)

<a id="warren"></a>

## Uma ponte de treliça de dois esboços

Abrir [Warren-12m .prtz](../../../examples/fem/Warren-12m.prtz). Debaixo **FEM** Na árvore, clique duas vezes **Truss 1** e escolher **Calcular**.

**Novo membro FEM** acrescenta um estudo independente. Na visão ou árvore, clique em um item para selecioná-lo e clique duas vezes para editá-lo. Edite o tipo de conjunto em um nó e o suporte, força ou momento em seu símbolo. Membros retos começam com juntas presas. Dê um duplo clique em uma seção para editar apenas esse membro.


Clique em um membro para ler sua força axial e tensão axial média σ = N/A. A mais sinal significa tensão, menos sinal significa compressão e 0 significa força axial insignificante. Clique em um nó para ler deslocamento e reação.

Os 13 nós e 23 membros carregam 5 cargas para baixo de 10 kN cada. Clique nos nós 1 e 13 para verificar se cada reação vertical é de 25 kN. A tensão axial exclui flexão.

Use **Mostrar deformação** e... **Forma original** Para comparar as duas formas. Em **Animação da deformação**, ajuste a escala para 1 para deslocamentos reais. A reprodução interpola um resultado estático. As forças permanecem na carga calculada.

Escolha o acorde ou diagonal na visão 3D para selecionar todo o seu esboço. Mude para o corpo para selecionar todos os esboços de um corpo. Confirme com **OK**. Escolha **Suporte Nodal** ou **Força** e clique em um nó. Clique em um membro para definir suas propriedades com **Seção de membros**. Para aplicar um momento, habilitar **3D quadro com juntas rígidas** ao criar o estudo.

Debaixo **Suporte Nodal**, escolha **Apoio fixo** No nó 1. No nó 13, escolha **Suporte de rolo** e set **Deslizando para a direção** Isso liberta X e todas as rotações enquanto restringem Y e Z **Restrições personalizadas** para outras combinações.


Enter amarras, forças em N, E em MPa e área A em mm2. Restrinja Z em todos os nós para uma trusa XY. Use as amarras reais para um modelo espacial. Os pinos têm apenas força axial. Confirme com **OK** E salvar o documento para manter as entradas e visibilidade do símbolo. Calcule novamente após reabrir.

### Atribua uma seção de biblioteca

Escolha **Atribuir seção** em uma parte ou montagem. Clique em vários membros na vista 3D. Clique novamente para remover um membro. Use **Escolha o perfil…** para abrir uma parte das mesas de engenharia. ZIMA-CAD lê o primeiro esboço do primeiro corpo. Use uma única área fechada delimitada por linhas, arcos ou círculos. Buracos são suportados.

Os contornos turquesa sentam-se nos pontos médios dos membros com seus centróides nos eixos. Enter o ângulo ou use ±90°. Para uma moldura, digite a constante de torção J da mesa de seção em mm4. Área e principais momentos de inércia vêm do esboço. E e G permanecem inalterados. **OK** salva os contornos e ângulos com o estudo. Dê um duplo clique em um esboço para rodar depois. **Mostre seções** Liga ou desliga os contornos. Editar a área ou os momentos de inércia manualmente separa esse perfil.

### Membros curvos

Selecione um arco circular no esboço. ZIMA-CAD permite o quadro rígido 3D e divide o arco em elementos retos curtos para análise. Cada intervalo entre juntas conectadas permanece selecionável como um membro. A seção segue a tangente. Rodar no meio do arco. Quando você seleciona um arco resolvido, N e N/A referem-se ao seu ponto médio. Esses valores podem variar ao longo da curva e excluir tensão de flexão. Use esta aproximação para membros esbeltos com um grande raio de curva em relação à profundidade da seção.

<a id="frame"></a>

## Aplique um momento em um nó

Em uma cópia da ponte, abra **Estudar configurações…** e habilitar **3D quadro com juntas rígidas**. Mantenha os esboços existentes. Reiniciar o estudo limpa as cargas, suportes e seções. Escolha **Apoio apertado** No nó 1. Selecionar **Momento**Clique no nó 3 e digite 100000 em Mz por 100 Nm sobre o Z global.


Em **Seção de membros**, verifique E, A, G, Iy, Iz, constante de torção J e ângulo de seção. Os defaults assumem um quadrado sólido e v = 0,3. Mudar A sozinho deixa as outras propriedades inalteradas.

Escolha **Calcular**. Clique em um nó para rotações em radianos e momentos de reação RM em eixos globais. Clique em um membro para os momentos finais M1 e M2 em seus eixos locais. Salve a parte ou montagem para manter as entradas.
