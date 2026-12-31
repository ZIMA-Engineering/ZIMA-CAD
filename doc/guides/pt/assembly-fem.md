# Montagem FEM

Corra **MEF de sólidos** Em uma montagem. Confirmar as fontes e ligações, então atribuir restrições e cargas para os corpos pretendidos. Mesh com T4 ou T10 e executar uma análise estática linear. Depois de editar uma fonte, regenerar explicitamente a Assembléia e repetir o cálculo.

## Âmbito de seleção

Escolha uma ocorrência completa ou um único corpo resultante para a próxima escolha. Selecione a ocorrência pretendida na Árvore ou Vista.

## Fontes e material

Inspecione cada fileira com o olho. Uma parte inteira inclui corpos ocultos e não reprimidos. As entradas booleanas consumidas são contadas apenas através do resultado. A Parte fornece o material.

## Transferência de carga

Adicione uma conexão e escolha dois corpos dividindo uma superfície. Colocação ou contato de borda sozinho não pode transferir carga.

## Uma corda espacial de esboços

Escolha **MEF de barras** Na... **FEM** Grupo. Na vista 3D, escolha cada parte. Mude para Body ou Sketch e clique em uma linha para refinar a seleção. Confirme com **OK**. Atribuir suportes e cargas diretamente para os nós resultantes. ZC usa suas posições na Montagem. Escolha se os membros que cruzam compartilham um nó. Membros que cruzam apenas em projeção, permaneçam separados. Confirme e salve a Assembléia. Veja o [bridge exemplo](fem.md#warren).

Para dobrar e torção, habilitar **3D quadro com juntas rígidas**. Enter [Momentos nodais](fem.md#frame) nos eixos globais da Assembléia.

## Soldadura de costura da resistência

Desenhe um caminho contínuo, sem ramificações de linhas e arcos circulares em um esboço de montagem no plano de contato. Escolha **Solda…** e... **A solda 3D**, então selecione **Soldadura de costura da resistência**. Escolha ambos os rostos de folha tocando e escolha o Sketch em **Caminho da costura**.

Enter a largura completa. Por 4 mm, deixe 2 mm em ambos os lados e ao redor das extremidades. Mantenha a faixa livre de buracos e bordas de folhas. Confirme com **OK**. Inclua as duas folhas e a solda **MEF de sólidos**. Apenas a carga de transferência da tira. A solda não adiciona massa. Depois de um Sketch editar, regenerar e remesh.

![Soldadura de costura da resistência](../images/pt/seam.png)

## Fim de uma solda contínua

Escolha as duas faces juntas. Você pode escolher uma cópia em particular em um padrão de montagem. Continue **Comprimento total** selecionados e habilitados **Limites de solda** Para uma corrida reta. Clique no campo inicial ou final e escolha um rosto, uma borda reta ou um vértice. Deixe um campo vazio para manter o fim original.

Um avião corta o depósito em seu próprio ângulo. Limpe a caixa de seleção para que a extremidade corte perpendicularmente à solda. Um vértice se projeta no eixo de solda. Uma borda reta usa seu ponto mais próximo do eixo. Escolha um vértice se a borda for paralela.

Use **Adicionar segmento** para incluir o lado oposto de uma costela. Para um bisel duplo, mantenha a mesma terra reta e escolha o bisel oposto. Regenerar depois de mover um suporte. Só a junta enfrenta carga de transferência.

![Fim de uma solda contínua](../images/pt/weld-limits.png)
