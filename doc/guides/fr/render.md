# Rendu

## Avant de commencer

Calculez les corps solides sources dans une pièce ou ouvrez un assemblage avec des
composants calculés. Définissez leurs couleurs et leur apparence, puis préparez une vue initiale.

## Étapes

1. Activez la racine de la pièce ou l’assemblage propriétaire et choisissez **Créer un rendu**.
2. Conservez **Corps visibles**, ou utilisez **Corps sélectionnés** pour choisir
   explicitement les sources. Dans un assemblage, ces options sont **Composants visibles**
   et **Composants sélectionnés**. Définissez les dimensions de l’image et la qualité
   d’échantillonnage, puis confirmez avec **OK**.
3. Ajoutez ou modifiez les caméras et les lumières selon les besoins. Sélectionnez
   la caméra active dans les propriétés du rendu.
4. Choisissez **Calculer le rendu**. L’onglet Rendu distinct affiche la
   progression et le résultat ; **Galerie de rendus** rouvre cet onglet.
5. Exportez l’image terminée en PNG ou JPEG. Utilisez **Enregistrer dans la pièce**
   pour conserver également l’image dans la pièce native, ou **Enregistrer dans l’assemblage**
   pour un assemblage. Enregistrez le document pour conserver la galerie dans `.prtz` ou `.asmz`.

Les champs sources permettent la sélection et le remplacement dans l’arbre ou la vue,
l’inspection indépendante avec l’œil et le retrait de la scène. Les composants répétés
et imbriqués conservent leurs positions, couleurs et textures propres. Le rendu ne
modifie pas leurs positions de construction.

![Propriétés du rendu d’assemblage](../images/dialogs/fr/assembly-render.png)

Dans les pièces et les assemblages, les symboles des caméras et des lumières gardent la même taille à l’écran pendant le zoom. Leur contour devient cyan au survol ou à la sélection.

## Points à vérifier

Le rendu utilise un instantané de la géométrie déjà calculée. Modifier la source
ne réécrit pas une ancienne image de rendu. Fermer l’onglet Rendu laisse la tâche
en cours ; **Arrêter le rendu** l’annule, et fermer le document propriétaire arrête
la tâche.

Un plus grand nombre d’échantillons peut réduire le bruit visible. Les images
conservées restent des enregistrements historiques et augmentent la taille du
document. L’animation et la réfraction du verre restent hors de ce périmètre.
Les scènes d’assemblage sont une extension de la version de développement ;
consultez le rapport de vérification lié pour leur disponibilité.

Voir le [rendu](../../RENDER.md).
