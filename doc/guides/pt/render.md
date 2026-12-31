# Renderizar

## Antes de começar

Calcule os corpos sólidos fonte em uma parte, ou abra uma montagem com componentes calculados. Defina suas cores e aparência, depois organize uma visão inicial.

## Passos

1. Ativar a raiz de parte ou a montagem proprietária e escolher **Criar renderização**.
2. Continue **Corpos visíveis**, ou usar **Corpos Selecionados** para escolher fontes explícitas. Em uma montagem, essas opções são **Componentes visíveis** e... **Componentes selecionados**. Defina as dimensões da imagem e qualidade de amostragem, então confirme **OK**.
3. Adicione ou edite câmeras e luzes conforme necessário. Selecione a câmera ativa em propriedades Render.
4. Escolha **Renderizar imagem**. A aba Render separada mostra o progresso e o resultado; **Galeria de renderizações** reabre a conta.
5. Exportar a imagem completa como PNG ou JPEG **Salvar para Parte** quando você também quer manter a foto dentro da parte nativa, ou **Salvar para a Assembléia** para uma Assembléia. Guarde o documento para guardar a galeria `.prtz` ou `.asmz`.

Campos de origem explícitos suportam seleção, substituição, inspeção e remoção de olhos independentes. Componentes repetidos e aninhados mantêm suas próprias posições, cores e texturas. Renderização não muda suas posições de construção.

![Propriedades do Render de Montagem](../images/dialogs/pt/assembly-render.png)

Câmera e símbolos de luz mantêm o tamanho da tela enquanto você amplia as peças e montagems. Hover sobre um símbolo ou selecioná-lo para destacar seu contorno em ciano.

## O que verificar?

Renderização usa um instantâneo de geometria já calculada. Edições de código fonte não reescrevem uma imagem renderizada antiga. Fechando a aba Render deixa seu trabalho funcionando;
**Pare de renderizar** Cancelou, e fechar o documento de posse parou o trabalho.

Mais amostras podem reduzir o ruído visível. Imagens mantidas permanecem registros históricos e aumentam o tamanho dos documentos. Animação e refração de vidro permanecem fora deste escopo. Cenas de montagem são um acompanhamento do desenvolvimento, veja o registro de verificação ligado para disponibilidade.

Veja [Renderizar](../../RENDER.md).
