# Assemblage

## Avant de commencer

Préparez des pièces ou des sous-assemblages natifs, puis créez un Assemblage (`.asmz`).
Chaque occurrence insérée possède sa propre identité et son propre placement.

En haut à droite, passez de **Assemblage** à **Mécanismes**, **FEM** ou **Rendu**. Changer de mode ne crée aucun objet. Pour démarrer une première étude ou scène, choisissez **Créer un FEM** ou **Créer un rendu**.

## Étapes

1. Utilisez **Insérer un composant** pour ajouter une pièce ou un assemblage imbriqué. Vérifiez
   son occurrence dans l’arbre.
2. Ouvrez les **Propriétés** de l’occurrence. Activez un champ de référence du
   composant, sélectionnez sa géométrie, puis la référence correspondante de
   l’assemblage propriétaire.
3. Choisissez la liaison proposée et sa valeur. Ajoutez des références
   indépendantes jusqu’à ne conserver que les libertés de translation et de
   rotation souhaitées.
4. Inspectez le placement et confirmez avec **OK**. **Annuler** rétablit l’état
   antérieur aux modifications en cours, y compris les placements dépendants.
5. Faites un clic droit sur le composant et choisissez **Activer** pour le modifier sur place. Une coche verte devant **Actif** indique le contexte d’édition. **Ouvrir** affiche la source dans un onglet distinct. Cliquez de nouveau sur **Actif** ou sur **Retour à l’assemblage** pour revenir.

Lors du choix d’une référence, une arête ou un point visible près du pointeur passe avant la face. Une cible sur un axe reste accessible à travers la matière. Le clic droit parcourt les choix et le clic gauche confirme.

## Actionner un quadrilatère sphérique

Placez [Spherical-4R.asmz](../../../examples/mechanisms/spherical-four-bar/Spherical-4R.asmz) et ses huit pièces dans un même dossier. Ouvrez l’assemblage, choisissez **Mécanismes** et activez **Spherical 4R** dans l’arbre. Sélectionnez **Évaluer les liaisons**, puis **Démarrer le moteur**. La manivelle fait un tour en six secondes pendant que le balancier oscille.

Les quatre axes de rotation doivent se couper en un même point. Fixez le bâti et utilisez un seul entraînement. En cas de singularité ou de position inaccessible, la dernière position valide est conservée. Cet exemple montre la cinématique sans vérifier le contact entre les solides.

## Fermer un mécanisme plan à quatre barres

Immobilisez le bâti. Reliez la manivelle et le balancier à deux pivots distincts du bâti. Dans les propriétés de la bielle, alignez le premier alésage sur le maneton. Sélectionnez le second alésage et le tourillon du balancier pour la dernière contrainte de coaxialité. Les axes doivent être parallèles et le balancier doit pouvoir tourner. Si deux positions sont possibles, passez de l’une à l’autre dans l’aperçu. OK enregistre les deux placements ensemble. Annuler les rétablit. Si la fermeture est impossible, vérifiez l’angle de la manivelle et les entraxes.

## Sphère ou cylindre contre un plan

Sélectionnez une face sphérique ou cylindrique d’un composant et une face plane ou un plan de
référence de l’autre. La ligne propose automatiquement **Tangente**. La sphère, le cylindre
ou le plan peut appartenir au composant mobile. Choisissez le côté de contact
avec le bouton d’inversion ; les deux icônes en forme d’œil permettent
d’inspecter les références indépendamment. Confirmez avec **OK**.

Une sphère conserve cinq degrés de liberté. Un cylindre en conserve quatre : son
axe reste parallèle au plan, à une distance égale à son rayon. La tangence ne
couple pas rotation et translation comme le ferait un roulement sans glissement. Elle ne comporte ni décalage
ni limites. Le contact porte sur le plan support ; les limites de la face
découpée et les collisions avec d’autres géométries ne sont pas vérifiées.

![Cylindre tangent à un plan : quatre degrés de liberté restants.](../images/dialogs/fr/tangent-cylinder.png)

Cylindre tangent à un plan : quatre degrés de liberté restants.

![Sphère tangente à un plan : cinq degrés de liberté restants.](../images/dialogs/fr/tangent-sphere.png)

Sphère tangente à un plan : cinq degrés de liberté restants.

## Points à vérifier

Seul l’assemblage propriétaire immédiat positionne un composant. Activez un
sous-assemblage avant de modifier ses placements internes. La scène de niveau
supérieur reste visible comme contexte, et la géométrie externe sert de référence
en lecture seule.

La géométrie actuellement calculée d’une pièce apparaît dans ses occurrences.
**Régénérer** résout explicitement les liaisons et les opérations
appartenant à l’assemblage ; changer d’onglet ne le fait pas. Les nouvelles
fonctions de matière sont créées dans les pièces, pas au niveau de l’assemblage.

Voir le [déroulement du travail en assemblage](../../USER_MANUAL.md#basic-assembly-workflow)
et les [références d’assemblage](../../ASSEMBLY_REFERENCES.md).

[Calcul par éléments finis en assemblage](assembly-fem.md)
