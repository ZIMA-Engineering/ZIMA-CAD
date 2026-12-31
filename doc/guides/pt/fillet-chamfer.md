# Fillet e Chamfer

## Antes de começar

Tenha um sólido calculado em um corpo editável ativo. Esses comandos selecionam as bordas do corpo de entrada na sua posição histórica.

## Passos

1. Escolha **Arredondamento** ou **Chanfro**. Criação e edição posterior usam a mesma janela de Propriedades do comando.
2. Clique nas bordas de entrada necessárias para adicioná-las ou removê-las, e reveja a lista selecionada.
3. Para Fillet, escolha um raio constante R ou variável R1 → R2 e verifique a direção. Para Chamfer, escolha A × A, A × B ou A + ângulo; verifique o lado de referência para valores assimétricos.
4. Selecionar **ZIMA** ou **OCCT** e revisar os segmentos tangentes automaticamente coletados. Removendo uma linha remove apenas esse segmento de borda, ZIMA não muda para OCCT após um cálculo fracassado.
5. Confirmar **OK** para calcular. **Cancelar** Descarta a mudança pendente.

## O que verificar?

O resultado deve seguir as bordas e lados pretendidos. Propriedades de reabertura exibem a entrada anterior para que as bordas possam ser reparadas ou substituídas. Clicar duas vezes em um filé expõe suas dimensões de parâmetros.

Um fracasso no primeiro OK relata o erro e mantém o rascunho aberto. Um segundo OK inalterado pode manter uma definição estruturalmente válida como não resolvida, que não torna sua geometria válida. Conserte através das Propriedades.

Veja [Uso de tratamento de bordas](../../USER_MANUAL.md#fillet-and-chamfer) e... [Regras do parâmetro](../../EDGE_TREATMENT_COMMANDS.md).
