# Chapa metálica

## Antes de começar

Ativar um corpo de partes editável e selecionar **Chapa metálica** usando os botões de espaço de trabalho. Use um modelo de folha calculada com Flats e Bends para o seguinte fluxo de trabalho de desenvolvimento.

## Passos

1. Abrir **Propriedades da chapa…**. Verifique a espessura do material e o fator K usado pela parte, confirme as configurações pretendidas.
2. Inspecione o modelo dobrado. Confirme as direções de dobra e os lados materiais antes de criar o estado desenvolvido.
3. Escolha **Desdobrar**. Mantenha todas as regiões elegíveis, ou habilite **Selecione características individuais** e selecione as regiões necessárias na Árvore ou Vista.
4. Confirmar **OK** e inspecionar a geometria desenvolvida. Salve a parte, então use a barra de ferramentas Sheet Metal **DXF** Comando para a exportação de padrão plano.
5. Use **Redobrar** Quando a seguinte história precisa do estado dobrado novamente.

## O que verificar?

Em uma borda selecionada, escolha **Primeiro fim**, **Ponto médio da borda** ou **Segundo fim**. A posição selecionada permanece ciano. Uma folha girada anexada tranca o plano de desenho, direção de rotação e troca lateral. Para uma guia de transição, selecione a borda circular. Mudar a largura mantém o final escolhido alinhado. O deslocamento salvo é medido do ponto médio do arco. Verifique depois de mudar o arco dos pais.

Para um corte de folha, use **Simétrico** Para viagens iguais em ambos os lados. -Limpe para ajustar
**Lado 1** e... **Lado 2** Separados. Não escolha nenhuma operação do segundo lado para um corte unilateral.

Unbend e Bend Back são operações de história, as definições anteriores permanecem disponíveis. Reabrir Propriedades para mudanças, ou usar Desfazer/Refazer para ações comprometidas.

Verifique as dimensões desenvolvidas contra seu processo de fabricação. Um fator K padrão não é uma calibração específica de material. **Chapa a partir do corpo** Reconhece pele tangente planar/cilíndrica suportada, a conversão arbitrária de forma livre está fora desse caminho de reconhecimento.

Veja [Chapa metálica](../../SHEET_METAL.md), [Está escrito:](../../SHEET_STATE_DEVELOPMENT.md) e... [Conversão e DXF](../../SHEET_EXCHANGE.md).

## Variantes planas para desenhos

Clique com o botão direito **Desdobrar** Na Árvore e escolher **Criar variante plana…**. A Mesa Familiar comum abre com uma nova linha e o Unbend selecionado está habilitado. Reveja o nome e confirme **OK**; **Cancelar** Descarta o rascunho. As fileiras existentes estão preservadas. Se o nome já for usado, um sufixo numérico é proposto.

Em **Configurações Globais → Folha de Metal**, pronto **Sufixo de variante plana**. O padrão `_flat` produz `bracket_flat` De... `bracket.prtz`. A configuração do projeto substitui o sufixo global. A variante resultante pode ser selecionada como uma fonte de desenho através do fluxo de trabalho familiar comum.

O Unbend não precisa ser o último. Operações posteriores mantêm suas definições e estados de supressão e funcionam normalmente. Mais tarde, Bend Back pode dobrar o resultado novamente; dependências quebradas permanecem erros de cálculo para o usuário reparar.

![Nome de variante plana em configurações globais](../images/pt/sheet-flat-settings.png)

## Mesas de dobra opcionais

Em **Configurações Globais → Folha de Metal**, abra **Editar tabelas de dobra…**. Selecione ou adicione um grupo de materiais tecnológicos, adicione espessuras de folha e entre nas ferramentas verificadas pela sua oficina. Esses grupos são independentes do material físico da Parte. Cada fileira armazena o nome do dado, abertura V, raio interno Ri, fator K, faixa de ângulo de curva aceita e fabricante opcional, soco e nota. O raio externo é Ri + espessura da folha. Um dado por si só não determina um K universal. Os grupos fornecidos não contêm calibrações de ferramentas inventadas.

Escolha uma ferramenta padrão para cada grupo / espessura. Habilite as tabelas e selecione um grupo em Configurações Globais para semear novas peças. **Propriedades da chapa…** Define a parte padrão; individual **Dobra** e... **Dobra por linha** Propriedades podem selecionar outra ferramenta compatível. **Valores manuais** mantém os números atuais editáveis. Por... **Chapa a partir do corpo**, apenas ferramentas correspondentes ao raio fonte são oferecidas, escolhendo uma mudança K e a nota de fabricação, preservando esse raio.

O editor **OK** Economiza o catálogo **Cancelar** Descarta o rascunho. Os dados da ferramenta também estão incorporados na Parte. Mais tarde, as edições do catálogo não mudam silenciosamente os modelos existentes. Em um desenho, use **Show/Erase → Símbolos** para mostrar o ângulo de dobra, Ri, morrer e abertura V, incluindo em uma variante Unbend. A tabela não calcula a capacidade da imprensa, o retorno ou colisões de máquinas.

![Dobrando editor de mesa com dados ilustrativos da oficina](../images/pt/bending-tools.png)
