# Assemblage

## Avant de commencer

Préparez des pièces ou des sous-assemblages natifs, puis créez un Assemblage (`.asmz`).
Chaque occurrence insérée possède sa propre identité et son propre placement.

Activez le nom du fichier pour les outils du document ou **Assemblage** pour la modélisation. Double-cliquez sur une branche ou choisissez **Activer** dans le menu contextuel. **Simulations** regroupe **Mécanismes**, FEM, CFD et **Analyse**.

Pour piloter un coude, exposez les angles TURN de la pièce et BEND du sous-assemblage dans les relations avec **Entrées des composants**. Reliez BEND à TURN puis ANGLE de l’assemblage parent à BEND. Passez ANGLE de 90° à 45° et choisissez **Régénérer**. Vérifiez les sources partagées avant de les enregistrer séparément. Les variantes de famille sont exclues.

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

## Découper et réutiliser les profilés d’une ossature

1. Enregistrez l’assemblage, choisissez **Ossature** et sélectionnez une esquisse. Choisissez un profilé et cliquez sur **Affecter à tout**. Pour une barre donnée, saisissez son angle en degrés dans **Rotation**.
2. Pour un raccord en T entre un montant et un arc, sélectionnez le nœud. Sur la ligne du montant, choisissez **Découper selon le profil** et réglez le champ **Jeu de soudage**. Si l’arc est un tube cintré, la découpe épouse sa surface extérieure. Si une barre droite rejoint l’extrémité de l’arc en formant un angle, vous pouvez choisir **Coupe d’onglet**. Les largeurs des deux profilés déterminent le plan de coupe.

Pour un raccord en V, tracez la traverse continue en un seul segment. Faites aboutir les deux diagonales du même côté en un point commun à l’intérieur du segment. ZC ajuste les diagonales à la traverse et calcule la coupe d’onglet entre elles en fonction de leurs largeurs.

Dans la vue d’ensemble, cliquez sur **Chercher les correspondances**. Vérifiez les paires proposées et cliquez sur **Utiliser les correspondances**. Le repère `02 ← 01` indique une autre occurrence de la pièce 01 à la position 02.

![Ossature rectangulaire comportant quatre positions et deux pièces distinctes](../images/fr/frame-copies.png)

Dans **Symétrie** ou **Répétition**, activez le champ source et cliquez sur la ligne de l’ossature dans l’arbre. L’ossature entière occupe une ligne. Après modification de l’esquisse, vérifiez les nouveaux profilés dans les propriétés de l’ossature et validez avec **OK**. La symétrie et la répétition les reprennent automatiquement. Cliquez sur un seul profilé pour le copier séparément. Après dissolution, les profilés actuels restent des sources distinctes. **Annuler** rétablit le lien avec l’ossature.

Pour placer un trou du côté opposé, sélectionnez la copie et modifiez le champ **Orientation de la copie**. Vérifiez les deux extrémités. La copie conserve les coupes de la pièce partagée, ce qui peut créer un jeu ou un chevauchement. Pour rétablir les coupes prévues à cette position, sélectionnez **Indépendant** dans **Pièce affectée**.

Après dissolution de l’ossature, vous modifiez les cotes ordinaires sur l’occurrence sélectionnée. La modification s’applique à toutes les occurrences de la même pièce. Si vous ouvrez les **Propriétés** d’une fonction avec une référence externe à l’assemblage, ZC revient à l’occurrence où cette référence a été créée.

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

## Routage et écoulement

Enregistrez l’assemblage. Dans **Routage**, sélectionnez une esquisse et une courbe 3D. Pour un parcours continu, utilisez des segments et des arcs de cercle coplanaires. Choisissez un tube rond, par exemple CHS 42,4 × 2,5. Indiquez les longueurs minimale et maximale des tronçons droits ou reprenez celles du profilé. Intégrez les raccords existants via leurs orifices. Vérifiez le perçage réel de chaque té.

Dans **Simulations → CFD → Réseau de conduites (1D)**, choisissez le parcours et un liquide. Pour un té horizontal à trois branches de 200 mm, réglez la pression totale d’entrée à 250 Pa et les deux sorties sur **À l’atmosphère**. Cliquez sur **Calculer**. Le débit entrant de 4,392 m³/h se répartit à parts égales. Les valeurs positives indiquent une entrée. Le débit du tube isolé sur l’image est nul.

![Débits et pressions aux cinq extrémités](../images/fr/pipe-network.png)

La masse volumique reste constante, y compris pour l’air à faible vitesse. Un raccord peut fournir `FLOW_ZETA` ou, pour les liquides, `FLOW_KV`. Pour les tubes droits, cochez l’option FEM avant **OK** afin de transférer la pression statique moyenne à chaque paroi interne. Ajoutez les appuis et les liaisons dans FEM. Répétez le transfert si l’écoulement change.

## Répétition hélicoïdale

Pour huit quarts de spire, original compris, alignez Z sur l’arbre. Dans **Répétition** circulaire, décochez **Cercle complet**. Pour un pas de 300 mm, réglez l’angle sur 90° et **Déplacement axial par pas** sur 75 mm. En répétition linéaire suivant Z, choisissez un espacement de 75 mm et **Rotation par pas** de 90°.
