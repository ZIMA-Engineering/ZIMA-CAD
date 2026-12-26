# Extrusion, révolution et paroi mince

## Avant de commencer

Activez un corps modifiable dans une pièce. Les nouvelles fonctions de matière
appartiennent aux pièces, y compris à une pièce activée dans un assemblage.

## Étapes

1. Choisissez **Extruder** ou **Révolution**. Définissez les références de
   placement, le plan de base et son éventuel décalage dans les propriétés.
2. Ouvrez **Esquisse** et dessinez le profil. Pour la révolution, définissez une ligne d’axe de construction verte. L’axe choisi est conservé ; sinon, la première ligne d’axe admissible est utilisée.
3. Terminez l’esquisse. Définissez la longueur d’extrusion ou l’angle de révolution
   et inspectez le sens indiqué par l’aperçu.
4. Choisissez **Ajouter** ou **Soustraire**. Pour des parois, choisissez **Fonction à paroi mince**, saisissez l’épaisseur et sélectionnez son côté ou une répartition symétrique.
5. Confirmez avec **OK** pour calculer et valider. Utilisez **Annuler** pour
   abandonner la définition en cours.

## Points à vérifier

Un profil fermé peut créer un solide ; un profil ouvert utilise un résultat de
type paroi mince ou surface pris en charge. **Jusqu’à…** nécessite une cible valide
atteinte par l’opération. **À travers tout** est disponible pour la soustraction.
Vérifiez le côté de matière sélectionné.

Rouvrez les **Propriétés** pour modifier la fonction. La vue montre temporairement
la géométrie d’entrée précédant la fonction. Un clic sélectionne ; un double-clic
affiche les cotes des paramètres.

Voir [extrusion, révolution et paroi mince](../../USER_MANUAL.md#extrusion-revolution-and-thin).

## Longueur du brut et dimensions de la pièce

Dans les relations de la pièce, saisissez `L = ` puis choisissez **Dimensions de la pièce** et **Longueur du brut avec coupes d’onglet**. Pour une surépaisseur de 5 mm dans un modèle en millimètres, utilisez `L = model.stock_length + 5`. Modifiez la ligne existante si `L` est déjà défini. Validez par **OK** et régénérez.

Pour un profilé droit, la longueur correspond à l’étendue du solide fini dans la direction d’extrusion, onglets compris. Pour un arc de cercle, elle suit la ligne médiane du profilé entre les angles extrêmes de coupe. Un quart de cercle de rayon 1 000 mm sans onglet donne 1 570,796 mm. Ajoutez séparément la correction de cintrage.

`model.box_x`, `model.box_y` et `model.box_z` donnent l’encombrement suivant les axes de la pièce. Une longueur commune du brut est indisponible pour plusieurs corps.

![Longueur du brut et dimensions de la pièce](../images/fr/length.png)
