# FEM

## Avant de commencer

Préparez un corps solide calculé dans une pièce et attribuez-lui des propriétés
de matériau adaptées. Choisissez une analyse correspondant au modèle physique
pris en charge.

## Étapes

1. Désactivez le corps courant pour atteindre la racine de la pièce et choisissez **FEM volumique**. Sélectionnez le corps source et l’analyse dans **Propriétés du corps FEM**, puis confirmez avec **OK**.
2. Définissez ses conditions : blocages mécaniques, forces ou pression pour un
   cas mécanique ; conditions thermiques prises en charge pour la conduction thermique.
3. Générez explicitement le maillage volumique. Vérifiez les diagnostics du
   maillage avant la résolution.
4. Lancez l’analyse adaptée dans le panneau FEM : **Statique linéaire**, **Analyse thermique stationnaire**, **Analyse thermomécanique**.
5. Sélectionnez les résultats de déplacement, de contrainte ou de température
   selon le cas. Inspectez les extrema et les points de mesure placés ; comparez
   les résultats après raffinement du maillage.

## Points à vérifier

L’analyse mécanique est une analyse statique élastique linéaire isotrope en petits
déplacements. L’analyse thermique est stationnaire. La dilatation thermique
optionnelle est un couplage unidirectionnel en petites déformations ; le mode
combiné inclut également les forces et la pression.

L’amplification de la déformée modifie l’affichage, pas le déplacement calculé.
L’animation illustre un cas statique, pas un comportement dynamique. Le contact,
la plasticité, le chauffage transitoire et les propriétés dépendant de la
température sont hors de ce périmètre.

Modifiez les définitions dans les propriétés et recalculez lorsque les données
d’entrée changent. L’enregistrement natif conserve les définitions FEM et les
références de mesure prises en charge. La réussite du maillage ou de la résolution
ne suffit pas à démontrer la précision du calcul d’ingénierie.

Voir les [capacités et limites du FEM](../../FEM_STATUS.md).

[Calcul par éléments finis en assemblage](assembly-fem.md)

<a id="warren"></a>

## Un pont en treillis à partir de deux esquisses

Ouvrez [Warren-12m.prtz](../../../examples/fem/Warren-12m.prtz). Sous **FEM** dans l’arbre, double-cliquez sur **Treillis 1** et choisissez **Calculer**.

**Nouvelle étude FEM de barres** ajoute une étude indépendante. Dans la vue ou l’arbre, cliquez pour sélectionner et double-cliquez pour modifier. Modifiez la liaison sur le nœud et l’appui, la force ou le moment sur son symbole. Les barres droites ont par défaut des liaisons articulées. Un double-clic sur le contour du profilé ne modifie que la barre choisie.

![Pont Warren dans la vue 3D avec appuis, charges et efforts axiaux](../images/fr/wire-fem.png)

Cliquez sur une barre pour lire l’effort normal et la contrainte axiale moyenne σ = N/A. Le signe + indique la traction, − la compression et 0 un effort normal négligeable. Cliquez sur un nœud pour lire le déplacement et la réaction.

Le pont comporte 13 nœuds et 23 barres. Cinq charges de 10 kN agissent vers le bas. Vérifiez aux nœuds 1 et 13 que chaque réaction verticale vaut 25 kN. La contrainte axiale exclut la flexion.

Comparez les deux formes avec **Afficher la déformation** et **Forme initiale**. Dans **Lecteur de déformation**, réglez le facteur sur 1 pour afficher les déplacements réels. L’animation interpole le résultat statique. Les efforts correspondent à la charge totale.

Dans la vue 3D, cliquez sur une ligne pour sélectionner toute l’esquisse. Passez à Corps pour choisir toutes les esquisses d’un corps. Validez par **OK**. Choisissez **Appui nodal** ou **Force**, puis cliquez sur un nœud. Pour **Section de barre**, cliquez sur une barre. Pour appliquer un moment, activez **Portique 3D à nœuds rigides** à la création de l’étude.

Dans **Appui nodal**, choisissez **Appui articulé fixe** au nœud 1. Au nœud 13, choisissez **Appui articulé mobile** et réglez **Direction du glissement** sur X. Le déplacement en X et les rotations restent libres. Les déplacements en Y et Z sont bloqués. Pour les autres combinaisons, utilisez **Blocages personnalisés**.

![Appui mobile au nœud 13 avec déplacement libre en X](../images/fr/warren-truss.png)

Entrez les blocages, les forces en N, E en MPa et la section A en mm². Pour un treillis dans le plan XY, bloquez Z à chaque nœud. En 3D, utilisez les liaisons réelles. Les barres articulées ne transmettent que des efforts axiaux. Validez avec **OK** et enregistrez le document pour conserver les données et la visibilité des symboles. Relancez le calcul à la réouverture.

### Affecter une section de la bibliothèque

Dans une pièce ou un assemblage, choisissez **Affecter une section**. Cliquez sur plusieurs barres dans la vue 3D. Cliquez à nouveau pour retirer une barre. Avec **Choisir un profil…**, ouvrez une pièce des tables techniques. ZIMA-CAD lit la première esquisse du premier corps. Utilisez une région fermée composée de segments, d’arcs ou de cercles. Les trous sont admis.

Les contours turquoise sont placés à mi-longueur, leur centre de gravité sur l’axe de la barre. Saisissez un angle ou utilisez ±90°. Pour un portique, indiquez la constante de torsion J en mm⁴ d’après les tables. L’aire et les moments principaux d’inertie proviennent de l’esquisse. E et G restent inchangés. **OK** enregistre les contours et les angles dans l’étude. Double-cliquez sur un contour pour le réorienter. **Afficher les sections** règle leur visibilité. Modifier manuellement l’aire ou les moments d’inertie détache le profil.

### Barres courbes

Sélectionnez un arc de cercle dans l’esquisse. ZIMA-CAD active le portique 3D à nœuds rigides et découpe l’arc en éléments droits courts pour le calcul. Chaque tronçon entre deux nœuds de liaison reste sélectionnable comme une seule barre. La section suit la tangente. Réglez son orientation au milieu de l’arc. Après le calcul, cliquez sur l’arc pour lire N et N/A en son milieu. Ces valeurs peuvent varier le long de l’arc et excluent la contrainte de flexion. Utilisez cette approximation pour les barres élancées dont le rayon de courbure est grand devant la hauteur de la section.

<a id="frame"></a>

## Appliquer un moment à un nœud

Sur une copie du pont, ouvrez **Paramètres de l’étude…** et activez **Portique 3D à nœuds rigides**. Gardez les esquisses sélectionnées. La réinitialisation efface les charges, les appuis et les sections. Au nœud 1, choisissez **Encastrement**. Choisissez **Moment**, cliquez sur le nœud 3 et saisissez 100000 dans Mz pour appliquer 100 N·m autour de l’axe Z global. Un signe négatif inverse le sens.

![Moment au nœud 3 et rotations bloquées au nœud 1](../images/fr/frame-moments.png)

Dans **Section de barre**, vérifiez E, A, G, Iy, Iz, la constante de torsion J et l’angle de la section. Les valeurs initiales supposent une section carrée pleine et ν = 0,3. Modifier A ne change pas les autres valeurs.

Cliquez sur **Calculer**. Un nœud indique les rotations θ en radians et les moments de réaction RM dans les axes globaux. Une barre indique les moments aux extrémités M1 et M2 dans ses axes locaux. Enregistrez la pièce ou l’assemblage pour conserver les données.
