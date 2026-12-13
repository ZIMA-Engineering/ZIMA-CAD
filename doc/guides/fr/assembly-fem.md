# Calcul par éléments finis en assemblage

Créez une analyse dans l’assemblage. Validez les sources et les liaisons, puis affectez les appuis et les charges aux corps voulus. Créez un maillage T4 ou T10 et lancez le calcul statique linéaire. Après modification d’une source, régénérez explicitement l’assemblage et relancez le calcul.

## Étendue de la sélection

Choisissez une occurrence de pièce entière ou un seul corps résultant pour la prochaine sélection. Sélectionnez la bonne occurrence dans l’arbre ou la vue.

## Sources et matériau

Contrôlez chaque ligne avec l’œil. Une pièce entière inclut les corps résultants masqués et non inhibés. Les entrées booléennes consommées comptent uniquement via le résultat. Le matériau vient de la pièce.

## Transmission des efforts

Ajoutez une liaison collée et choisissez deux corps partageant une surface. Le positionnement ou le seul contact par une arête ne transmettent aucun effort.
