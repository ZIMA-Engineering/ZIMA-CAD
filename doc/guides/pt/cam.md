# CAM

## Antes de começar

Prepare o estoque calculado e os corpos alvo em uma parte, além de corpos fixos quando necessário. Desativar o corpo atual para alcançar **Criar CAM**. Para moagem de bolso ou contorno, prepare um perfil nativo anterior.

## Passos

1. Escolha **Criar CAM**. Selecione o estoque, o alvo e os acessórios, então coloque a estrutura de trabalho da instalação.
2. Abrir **Máquina** e... **CAM ferramentas**. Revise os limites de viagem, geometria de ferramentas, condições de corte e o deslocamento da origem do trabalho. Quando necessário, defina contato e mandíbula-top Sketches e seus lados orientados em **Esboços de Apertar**.
3. Em **Operações de usinagem**, escolha **Adicione o rosto**, **Adicione o bolso**, **Adicionar contorno** ou **Adicione operação manual**. Para um bolso ou contorno, clique no **Perfil de usinagem** campo de referência e selecione um esboço anterior na árvore ou vista. Defina os níveis superior e inferior, incrementos de profundidade, licenças, liberação e direção do caminho da ferramenta. Preparar **Aproxime-se** para um bolso, para um contorno, escolha **Lá dentro** ou **Lá fora**. Reveja a ordem de operação. O editor **OK** retorna alterações no rascunho de configuração; confirme a configuração **OK** para cometê-los.
4. Escolha **Calcular CAM**. Inspecione o **Programa NC genérico**, movimento de ferramenta associado e estoque restante calculado.
5. Reveja os relatórios de colisão e pinçamento. Use **Exportar texto genérico NC…** Só com seu significado genérico.

## O que verificar?

Depois do cálculo, pressione **Comece** seguir o bloco NC destacado e a ferramenta.
**Pausa** Mantenha a posição. **Pare** Volta ao primeiro movimento. Arraste a barra superior para procurar através do programa ou a barra inferior para inspecionar um único movimento. Velocidade de reprodução varia de 0,25× a 50×. A estimativa do tempo usa comprimentos de caminho e feeds programados, incluindo corredeiras. Exclui mudanças de ferramenta e aceleração do fuso. As ações restantes mostram o resultado final calculado durante a reprodução.

Para rever uma configuração de giro, importar `Machines/Turning/Two_axis_lathe.prtz` no editor de máquinas. Abrir `Fixtures/Chucks/Spindle_three_jaw.prtz` separadamente para inspecionar o eixo, Chuck e três mandíbulas. Ambos os exemplos são editáveis. A colocação é manual e caminhos de giro não podem ser calculados.

Caminhos amarelos representam alimentação de corte; caminhos vermelhos tracejados representam movimento rápido. Cálculo explícito verifica os limites da máquina e simula o material varrido, passar pelo resultado não recalcula o material.

Moagem de bolso e contorno é de três eixos, usinagem 2.5D de regiões nativas fechadas de Sketch paralelas à configuração XY plano, incluindo ilhas e loops desconectados. Requer uma porção cilíndrica de corte plano. A entrada usa um mergulho de corte e as transferências se retraem para a liberação. **Tolerância ao caminho** liga a aproximação de curvas não circulares; linhas e arcos circulares retêm caminhos analíticos.

Esboços de aperto definem regiões orientadas de exclusão/contato e verificação do maxilar. Corpos reais continuam a ser obstáculos adicionais. Uma interseção de corte ou faca com um suporte ou volume de exclusão é uma colisão. Remoção abaixo do topo da mandíbula e perda de contato geram avisos distintos; contato geométrico restante não prova força de retenção suficiente. Resultados de colisão não podem se tornar estoque para uma montagem posterior.

Configuração **Cancelar** Descarta as edições pendentes. Reabrir um resultado atual não repete simulação. Operações manuais suportam movimento linear e circular XY. Controlador pós-processadores, giro, movimento de 4/5 eixos, entrada adaptativa/amplada, colocação automática da biblioteca e conversão arbitrário-sólida da ferramenta permanecem indisponível. Exportar NC genérico não é código de máquina pronto para controle.

Veja [CAM fluxo de trabalho](../../USER_MANUAL.md#first-stage-cam-workflow) e... [Perfis atuais de fresamento](../../CAM_BODY_DESIGN.md#profile-milling-stage-2026-11-26).
