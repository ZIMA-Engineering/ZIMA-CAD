# Extrusão, Revolução e Magro

## Antes de começar

Ative um corpo editável em uma parte. Novas características do material pertencem a peças, incluindo uma parte ativada dentro de uma montagem.

## Passos

1. Escolha **Extrudar** ou **Revolução**. Defina as referências de colocação, plano base e qualquer deslocamento de avião em Propriedades.
2. Abrir **Esboço** e desenhar o perfil. Para a Revolução, definir uma linha central de construção verde como o eixo. O eixo selecionado é mantido, caso contrário a primeira linha central elegível é usada.
3. Termine o Esboço. Ajuste o comprimento da extrusão ou ângulo de revolução e inspecione a direção mostrada pela pré-visualização.
4. Escolha **Adicionar** ou **Subtrair**. Para as paredes, escolha **Fachada fina**, entre na espessura e selecione seu lado ou distribuição simétrica.
5. Confirmar **OK** Para calcular e comprometer. Use **Cancelar** Descartar a definição pendente.

## O que verificar?

Um perfil fechado pode criar um sólido, um perfil aberto usa uma parede fina ou resultado de superfície suportado. **Até…** requer um alvo válido atingido pela operação.
**Através de tudo** Está disponível para subtração. Verifique o lado do material selecionado.

Reabrir **Propriedades** para editar. A Vista mostra temporariamente a entrada antes da funcionalidade. Um único clique seleciona, duplo-clique expõe as dimensões dos parâmetros.

Veja [Extrusão, Revolução e Magro](../../USER_MANUAL.md#extrusion-revolution-and-thin).

## Comprimento das ações e dimensões das partes

Em parte **Relações**, digite `L = ` e escolher **Medições das partes** Então... **Comprimento do estoque, incluindo mitras**. Para uma mesada de 5 mm em um modelo milimétrico, use `L = model.stock_length + 5`. Edite a atribuição existente se `L` Já está definido. Clique **OK** e regenerar.

O estoque reto usa a extensão do sólido acabado ao longo da direção de extrusão, incluindo mitras. Uma curva circular usa a seção central entre os ângulos de corte extremos. Um quarto de círculo com um raio de 1.000 mm e extremidades quadradas se desenvolve para 1.570.796 mm. Adicione qualquer margem de processo para dobrar separadamente.

`model.box_x`, `model.box_y` e... `model.box_z` Dê as dimensões limite ao longo dos eixos Part, útil para verificar a liberação. Um tamanho comum de estoque não está disponível para vários corpos.

![Comprimento das ações e dimensões das partes](../images/pt/length.png)
