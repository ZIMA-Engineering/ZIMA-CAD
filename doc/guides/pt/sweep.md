# Varrer

## Antes de começar

Ative um corpo editável. Escolha **Varredura 2D**, **Varredura 3D** ou
**Varredura helicoidal** De acordo com o caminho que você precisa, eles são ferramentas separadas.

## Passos: 2D Varrer

1. Coloque o contêiner e selecione seu **XY / XZ / YZ** Plano do caminho.
2. Abrir **Esboço do caminho…**. Desenhe um caminho aberto conectado ou uma corrente fechada suportada. Um caminho aberto pode começar longe da Origem, sua direção de autoria determina a primeira estação. Termine o Sketch.
3. Abra a primeira estação **Esboço** E definir um perfil não vazio. Seu plano é perpendicular ao caminho tangente.
4. Adicione perfis posteriores onde for necessário. Uma estação vazia mais tarde herda o perfil anterior; a estação de fechamento de um caminho fechado usa o primeiro perfil. Um perfil diferente cria uma transição.
5. Selecionar **Corpo**, **Fachada fina** ou **Face**Reveja a operação do material e confirme **OK**. **Cancelar** Descarta as edições pendentes.

## O que verificar?

Um resultado de parede fina precisa de espessura e lado; um resultado de superfície é sem tampa e aditivo apenas. Em 3D varredura, use **Ordem dos pontos** Para combinar os limites do perfil. Helix Sweep requer seu círculo base/ponto de partida, guia radial, pitch e seção transversal.

**Precisão personalizada** muda a tolerância de aproximação do corpo em milímetros, não apenas exibir qualidade. Preservar a precisão exigida pelo seu modelo.

Veja [Varredura 2D](../../SWEEP_2D.md), [Varredura 3D](../../3D_CURVE_AND_SWEEP.md) e... [Varrer Helical](../../HELICAL_SWEEP.md).

## Mangueira ou cabo

Em **Propriedades de flexibilidade**, selecione **Mangueira ou cabo**. Escolha um rosto ou o item da árvore de uma varredura aberta 2D ou 3D. Use um corpo separado para esta varredura. Defina o raio de dobra mínimo, ou digite 0 para desativar a verificação. Um viés de 0,5 distribui o arco simétrico.

Escolha **Tente** e arrastar o controle roxo. A última ponta se move ao longo de seu acorde. Cada intervalo mantém seu comprimento. As pegas intermediárias ficam paradas e permitem rotação a menos que uma tangente 3D corrija a direção. Para viagens lineares, você pode ligar a entrada a uma junta deslizante. Uma mangueira esticada limita a viagem. Uma curva impossível mantém a última pose válida.

![Mangueira ou cabo](../images/pt/hose.png)

Em **Propriedades do mecanismo**, escolha **Adicione uma entrada flexível**. Selecionar **Movendo acessórios** Para a mangueira e escolher um membro de mecanismo para cada extremidade. Selecione a mangueira para manter uma extremidade fixa em relação ao seu corpo. A pose inicial define o deslocamento de montagem e orientação. Coloque as extremidades nos acessórios e deixe folga para dobrar antes de começar. Depois de preparar o movimento, arraste um encaixe em movimento ou gire seus anéis dentro das liberdades comuns disponíveis. X segue a tangente.

![Movendo acessórios](../images/pt/hose-ends.png)
