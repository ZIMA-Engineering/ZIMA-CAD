# Tôlerie

## Avant de commencer

Activez un corps de pièce modifiable et sélectionnez **Tôlerie** avec les boutons
des espaces de travail. Utilisez un modèle de tôle calculé avec des plats et
des plis définis pour le déroulement de mise à plat suivant.

## Étapes

1. Ouvrez les **Propriétés de tôlerie…**. Vérifiez l’épaisseur de matière et le
   facteur K utilisés par la pièce ; confirmez les paramètres souhaités.
2. Inspectez le modèle plié. Confirmez les sens des plis et les côtés de matière
   avant de créer l’état développé.
3. Choisissez **Déplier**. Conservez toutes les zones admissibles, ou activez
   **Sélectionner des fonctions individuelles** et sélectionnez les zones
   nécessaires dans l’arbre ou la vue.
4. Confirmez avec **OK** et inspectez la géométrie développée. Enregistrez la pièce, puis utilisez la commande **DXF** de la barre d’outils Tôlerie pour l’export de mise à plat pris en charge.
5. Utilisez **Replier** lorsque la suite de l’historique nécessite à nouveau l’état plié.

## Points à vérifier

Sur l’arête, choisissez **Première extrémité**, **Milieu de l’arête** ou **Seconde
extrémité**. La position active apparaît en cyan. La liaison à l’arête verrouille le
plan d’esquisse, le sens de rotation et la permutation des côtés de la tôle de
révolution. Pour une languette de transition, sélectionnez l’arête circulaire.
L’extrémité choisie reste alignée quand la largeur change. Le décalage est enregistré
par rapport au milieu de l’arc. Vérifiez-le après toute modification de l’arc de départ.

Pour une découpe de tôle de même profondeur des deux côtés, cochez **Symétrique**.
Décochez cette option pour régler **Côté 1** et **Côté 2** séparément. Désactivez la
découpe du second côté pour une découpe unilatérale.

Déplier et Replier sont des opérations d’historique ; les définitions précédentes
restent disponibles. Rouvrez les propriétés pour les modifier, ou utilisez
Annuler/Rétablir pour les actions validées.

Vérifiez les dimensions développées par rapport à votre procédé de fabrication.
Un facteur K par défaut n’est pas un étalonnage propre au matériau. **Tôle depuis un corps** reconnaît les peaux planes et cylindriques tangentes prises en
charge ; la conversion de formes libres arbitraires est hors de cette procédure
de reconnaissance.

Voir la [tôlerie](../../SHEET_METAL.md), les [états de tôle](../../SHEET_STATE_DEVELOPMENT.md)
et la [conversion et le DXF](../../SHEET_EXCHANGE.md).

## Variantes dépliées pour les dessins

Cliquez avec le bouton droit sur un **Dépliage** dans l’arbre et choisissez
**Créer une variante dépliée…**. La table de famille habituelle s’ouvre avec
une nouvelle ligne et le dépliage sélectionné activé. Vérifiez le nom et
confirmez avec **OK** ; **Annuler** abandonne le brouillon. Les lignes existantes
sont conservées. Un numéro est proposé si le nom est déjà utilisé.

Dans **Paramètres globaux → Tôlerie**, réglez le **Suffixe du nom de la variante
dépliée**. `_flat` donne par exemple `support_flat` à partir de `support.prtz`.
La configuration du projet est prioritaire sur la valeur globale. La variante
peut ensuite être choisie comme source de dessin avec la sélection de famille
habituelle.

Le dépliage ne doit pas nécessairement être la dernière opération. Les
définitions et états de suppression suivants restent inchangés et sont calculés
normalement. Un repliage ultérieur peut replier le résultat ; les dépendances
invalides restent des erreurs de calcul à corriger par l’utilisateur.

![Suffixe des variantes dépliées](../images/fr/sheet-flat-settings.png)

## Tables de pliage facultatives

Dans **Paramètres globaux → Tôlerie**, ouvrez l’éditeur des tables de pliage.
Sélectionnez ou ajoutez un groupe technologique de matériaux, des épaisseurs et
les outils validés dans votre atelier. Ces groupes sont indépendants du matériau
physique de la pièce. Chaque ligne contient le nom de la matrice, l’ouverture V,
le rayon intérieur Ri, le facteur K, la plage d’angles et, facultativement, le
fabricant, le poinçon et une note. Le rayon extérieur vaut Ri + épaisseur.
Une matrice seule ne définit pas un K universel. Les groupes fournis ne
contiennent aucun étalonnage d’outil inventé.

Choisissez un outil par défaut pour chaque groupe et épaisseur. Activez les
tables et choisissez un groupe dans les paramètres globaux pour les nouvelles
pièces. Les propriétés de tôlerie définissent le défaut de la pièce ; les
propriétés de chaque pli ou pli suivant une ligne permettent de choisir un autre
outil compatible. Les valeurs manuelles conservent les nombres actuels.
Pour **Tôle à partir d’un corps**, seuls les outils correspondant au rayon source
sont proposés. Le choix modifie K et la note de fabrication et conserve ce rayon.

**OK** dans l’éditeur enregistre le catalogue ; **Annuler** abandonne le brouillon.
Les données de l’outil affecté sont aussi intégrées à la pièce. Modifier le
catalogue ne modifie pas automatiquement les modèles existants. Dans un dessin,
**Afficher/Masquer → Symboles** affiche l’angle, Ri, la matrice et V, y compris
pour une variante dépliée. La table ne calcule ni l’effort de presse, ni le
retour élastique, ni les collisions de machine.

![Éditeur des tables avec des données d’atelier illustratives](../images/fr/bending-tools.png)
