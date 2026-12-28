# Calcul par éléments finis en assemblage

Créez une analyse dans l’assemblage. Validez les sources et les liaisons, puis affectez les appuis et les charges aux corps voulus. Créez un maillage T4 ou T10 et lancez le calcul statique linéaire. Après modification d’une source, régénérez explicitement l’assemblage et relancez le calcul.

## Étendue de la sélection

Choisissez une occurrence de pièce entière ou un seul corps résultant pour la prochaine sélection. Sélectionnez la bonne occurrence dans l’arbre ou la vue.

## Sources et matériau

Contrôlez chaque ligne avec l’œil. Une pièce entière inclut les corps résultants masqués et non inhibés. Les entrées booléennes consommées comptent uniquement via le résultat. Le matériau vient de la pièce.

## Transmission des efforts

Ajoutez une liaison collée et choisissez deux corps partageant une surface. Le positionnement ou le seul contact par une arête ne transmettent aucun effort.

## Treillis spatial à partir d’esquisses

Dans le groupe **FEM**, choisissez **FEM sur barres**. Sélectionnez les occurrences des pièces dans la vue 3D. Passez à Corps ou Esquisse et cliquez sur une ligne pour affiner la sélection. Validez par **OK**. Affectez les appuis et les charges directement aux nœuds créés. ZC utilise leur position dans l’assemblage. Choisissez si les barres qui se croisent partagent un nœud. Un croisement en projection seule ne crée aucune liaison. Validez puis enregistrez l’assemblage. Voir [l’exemple du pont](fem.md#warren).

Pour la flexion et la torsion, activez **Portique 3D à nœuds rigides**. Saisissez les [moments aux nœuds](fem.md#frame) dans les axes globaux de l’assemblage.

## Soudure à la molette

Dans le plan de contact, tracez dans une esquisse d’assemblage un chemin continu de segments et d’arcs de cercle sans branchement. Choisissez **Soudure…**, **Soudure 3D** puis **Soudure à la molette**. Sélectionnez les deux faces de tôle en contact et choisissez l’esquisse dans **Trajectoire de soudure**.

Saisissez la largeur totale. Pour 4 mm, prévoyez 2 mm de chaque côté et autour des extrémités. La bande doit rester sur les deux tôles et éviter les trous. Validez par **OK**. Incluez les deux tôles et la soudure dans **FEM volumique**. Seule la bande transmet la charge, sans ajout de masse. Après modification de l’esquisse, régénérez l’assemblage et refaites le maillage.

![Soudure à la molette](../images/fr/seam.png)
