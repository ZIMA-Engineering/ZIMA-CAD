# Montagem

## Antes de começar

Prepare peças nativas ou subconjuntos, então crie uma montagem (`.asmz`). Cada ocorrência inserida tem sua própria identidade e localização.

Ativar o nome do arquivo para ferramentas de documentos ou **Montagem** para modelar. Clique duas vezes em um ramo ou clique com o botão direito e escolha **Ativar**. **Simulações** Grupos **Mecanismos**FEM, CFD e **Análise**.

Para dirigir um cotovelo, expor o ângulo TURN na parte e dobra no subconjunto usando **Entradas de componentes** em Relacionamentos. Ligue o dobrador à curva e o ângulo dos pais a dobra **Regenerar**. Verifique as fontes compartilhadas antes de salvar cada uma. Variantes familiares estão excluídas.

## Passos

1. Use **Inserir componente** para adicionar uma parte ou conjunto aninhado. Reveja sua ocorrência na Árvore.
2. Abra a ocorrência **Propriedades**. Arme um campo de referência de componentes, selecione sua geometria, e então selecione a referência correspondente de posse-Assembly.
3. Escolha o parceiro oferecido e valor. Adicione referências independentes até que as liberdades translacionais e rotacionais permaneçam.
4. Inspecione a colocação e confirme **OK**. **Cancelar** Descarta mudanças pendentes e restaura as posições anteriores, incluindo componentes dependentes.
5. Clique com o botão direito de um componente e escolha **Ativar** Para editá-lo no lugar. Um cheque verde ao lado **Ativo** marca o contexto de edição. **Abrir** mostra a fonte em uma aba separada. Escolha **Ativo** De novo ou **Voltar à montagem** Para voltar.

Em campos de referência, mire perto de uma borda visível ou aponte para pegá-la antes de seu rosto. Você também pode escolher um eixo através do material. O botão direito dos candidatos, o botão esquerdo confirma.

## Aparar e reutilizar os membros do quadro

1. Salve a montagem, escolha **Estrutura de perfis** e selecione um esboço. Escolha uma seção e clique **Atribuir a todos**. Selecione um membro para entrar em seu ângulo em graus abaixo **Rotação do perfil**.
2. Para um post de encontro com um arco em uma junta T, selecione o nó. Na fila do correio, escolha **Aparar por seção** e definir o **Gap de solda**. Se o arco é um tubo dobrado, o corte segue sua superfície exterior. Em uma esquina onde o membro reto encontra o fim do arco em um ângulo, você pode escolher **Mitre**. Ambas as larguras da seção determinam o plano de corte.

Para uma junta V, desenhe o trilho contínuo como um único segmento. Terminar os dois aparelhos no mesmo ponto dentro do segmento, aproximando-se do mesmo lado. ZC apara os dois suportes para o trilho e corta uma mitra entre eles com base em suas larguras.

Na visão geral clique **Encontre fósforos**. Reveja os pares propostos e clique **Use fósforos**. O rótulo `02 ← 01` marca uma segunda ocorrência da Parte 01 na posição 02.

![Quadro retangular com quatro posições e duas partes distintas](../images/pt/frame-copies.png)

Por um... **Espelhar** ou **Padrão**, ativar o campo de origem e clique na linha de quadros na árvore. O quadro inteiro ocupa uma fileira. Depois de mudar um esboço, reveja novos membros nas Propriedades do Quadro e confirme com **OK**. Ambas as cópias seguem a nova assinatura automaticamente. Escolha um membro para copiá-lo sozinho. A dissolução do quadro mantém os membros atuais como fontes separadas. **Desfazer** restaura o link para o quadro.

Para fazer um buraco no lado oposto, selecione a cópia e mude **Entendido, orientação**. Inspecione ambas as extremidades. A cópia mantém os cortes da parte compartilhada, que pode deixar uma lacuna ou uma sobreposição. Para restaurar os cortes projetados para essa posição, definir **Atribuído parte** para **Independente**.

Depois de dissolver o quadro, edite dimensões comuns na ocorrência selecionada. As mudanças afetam todas as ocorrências da mesma parte. Abrindo **Propriedades** para uma característica com uma referência externa de montagem leva você à ocorrência onde essa referência foi criada.

## Dirigindo uma barra esférica de quatro barras

Continue [Esférico-4R .asmz](../../../examples/mechanisms/spherical-four-bar/Spherical-4R.asmz) e suas oito partes em uma pasta. Abra a Montagem, escolha **Mecanismos** e ativar **Esférico 4R** Na Árvore. Escolha **Avaliar restrições** e... **Ligar o motor**. A manivela gira uma vez em seis segundos enquanto o roqueiro balança para frente e para trás.

Os quatro eixos revoltosos devem se encontrar em um ponto. Derrube a base e use uma unidade. Um comando singular ou inalcançável mantém a última posição válida. O exemplo demonstra cinemática e não verifica contato entre sólidos.

## Fechando uma ligação plana de quatro barras

Apoie a parte da moldura. Ligue a manivela e o roqueiro para separar pivôs na moldura. Nas propriedades do acoplador, alinhar seu primeiro furo com o manivela. Selecione o segundo furo e o pino de roqueiro para o último coaxial mate. Os eixos devem ser paralelos e o roqueiro livre para virar. Quando duas posições forem possíveis, troque entre elas na pré-visualização. OK salva ambos os lugares juntos. Cancele as restaurações. Se os pinos estão fora de alcance, ajuste o ângulo da manivela ou verifique o espaçamento do eixo.

## Esfera ou cilindro contra um avião

Selecione uma face esférica ou cilíndrica em um componente e uma face planar ou plano datum no outro. A fila oferece **Tangent** automaticamente. Ou o suporte curvo ou o avião pode pertencer ao componente em movimento. Use o botão lateral para escolher qual lado do plano toca o suporte curvo; os dois controles oculares inspecionam as referências de forma independente. Confirme com **OK**.

Uma esfera mantém cinco graus de liberdade. Um cilindro retém quatro: seu eixo permanece paralelo ao plano a uma distância igual ao seu raio. Tangency não faz rotação de casal para tradução como rolando sem escorregar seria. Não tem distância ou limites. O contato é definido contra o plano de apoio, ele não verifica o limite da face aparada ou colisões com outra geometria.

![Cilindro tangente a um avião: quatro graus restantes de liberdade.](../images/dialogs/pt/tangent-cylinder.png)

Cilindro tangente a um avião: quatro graus restantes de liberdade.

![Esfera tangente a um avião: cinco graus restantes de liberdade.](../images/dialogs/pt/tangent-sphere.png)

Esfera tangente a um avião: cinco graus restantes de liberdade.

## O que verificar?

Apenas a Montagem imediata posiciona um componente. Ative uma submontagem antes de editar suas posições internas. A cena de alto nível permanece visível como contexto, e geometria externa é material de referência somente leitura.

A geometria da parte calculada atual aparece em suas ocorrências. **Regenerar** Soluciona explicitamente parceiros e operações de Assembly; mudar de abas não. Novas características materiais são de autoria em Parts, não no nível de montagem.

Veja [Fluxo de trabalho de montagem](../../USER_MANUAL.md#basic-assembly-workflow) e... [Referências da montagem](../../ASSEMBLY_REFERENCES.md).

[Montagem FEM](assembly-fem.md)

## Rota e fluxo de tubos

Salvem a montagem. Em **Rota**, selecione um esboço e uma curva 3D. Use linhas e curvas circulares em um avião para uma corrida conectada. Escolha um tubo redondo como CHS 42,4 × 2,5. Defina comprimentos mínimos e máximos para peças retas ou herde-as do perfil. Incluir acessórios existentes pelos seus portos. Verifique a abertura física em cada tee.

Em **Simulações → CFD → Rede de tubos (1D)**, escolha a rota e líquido. Para um tee horizontal com três 200 mm de pernas, definir a pressão total entrada para 250 Pa e ambas as saídas para **Aberto para a atmosfera**. Clique **Calcular**. O fluxo de entrada de 4,392 m3/h divide-se igualmente. Valores positivos indicam entrada. O tubo separado na imagem não tem fluxo.

![Fluxo e pressão nas cinco extremidades](../images/pt/pipe-network.png)

Use densidade constante apenas, incluindo para o ar de baixa velocidade. Um ajuste pode fornecer `FLOW_ZETA` ou, para líquidos, `FLOW_KV`. Para tubos retos, marque a opção FEM antes **OK** para copiar a pressão estática em cada parede interna. Adicione suportes e conexões em FEM, repita a transferência após as mudanças de fluxo.

## Padrão ao longo de um parafuso

Para oito quartos de vôos, incluindo o original, alinhar Z com o eixo. Em uma circular **Padrão**, claro **Círculo completo** e definir 90° e **Passo axial** 75 mm para um campo de 300 mm. Em um padrão linear ao longo de Z, ajuste 75 mm espaçamento e **Rotação por passo** 90°.
