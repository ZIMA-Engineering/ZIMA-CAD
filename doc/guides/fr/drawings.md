# Dessins

## Avant de commencer

Préparez une pièce ou un assemblage source. Un dessin (`.drwz`) enregistre son
lien vers la source, ses feuilles, ses vues et ses annotations.

## Fichiers initiaux et vues par défaut

Dans **Paramètres globaux > Dessin**, choisissez un dessin initial (`.drwz`) avec vos feuilles, votre cadre et votre cartouche. **Parcourir**, **Créer un nouveau** et **Ouvrir pour modifier** permettent de choisir ou modifier le modèle. Créer/Ouvrir enregistre également les paramètres. Un dessin initial ne contient ni sources de modèle ni vues.

Choisissez la vue Front, Back, Left, Right, Top, Bottom ou isométrique, son affichage et les arêtes tangentes (épaisses, fines ou masquées). Ces choix apparaissent dès l’aperçu de placement. Si **Ouvrir les propriétés après le placement d’une vue** est désactivé, le clic de placement crée directement la vue. Échap annule. Les vues projetées héritent des paramètres de leur parent.

![Fichiers initiaux et vues par défaut](../images/dialogs/fr/drawing-settings.png)

## Étapes

1. Choisissez **Fichier > Nouveau**, sélectionnez **Dessin** dans la boîte de dialogue et saisissez un nom. Confirmez avec **OK** et choisissez le modèle source, ou utilisez **Dessin** dans l’en-tête de l’arbre de la source ouverte.
2. Vérifiez le format de la feuille, le cadre et le cartouche. **Format** modifie
   la feuille active ; le **+** en bas ajoute une autre feuille.
3. Choisissez **Insérer une vue** et placez la vue. Si les propriétés s’ouvrent, vérifiez l’orientation, l’échelle et l’affichage, puis confirmez avec **OK**.
4. Ajoutez les cotes et les textes nécessaires. **Afficher / masquer les cotes…** expose les
   cotes, les axes et la géométrie auxiliaire pris en charge de la source dans
   une vue sélectionnée.
5. Enregistrez le dessin, puis utilisez l’export approprié pour un PDF, un DXF de
   la feuille courante ou une image d’une feuille ou d’une zone.

## Points à vérifier

Vérifiez l’échelle, les références des annotations et la lisibilité du texte avant
l’export. La coordonnée X de la feuille augmente vers la gauche à partir de
l’origine située en bas à droite ; ce choix est intentionnel. Changer le format
préserve cette convention d’ancrage.

Les propriétés de la vue permettent également de modifier les vues existantes.
Annuler abandonne les modifications en cours. Utilisez **Régénérer**
pour actualiser le dessin à partir des données actuelles de la source. Une
référence manquante devient non résolue au lieu de se rattacher silencieusement
à une autre arête.

Voir le [déroulement du travail de dessin](../../USER_MANUAL.md#basic-drawing-workflow)
et les [dessins](../../DRAWINGS.md).

## Format de feuille

Choisissez A3 dans la liste des formats. Le modèle fourni passe du format A4 portrait (210 × 297 mm) au format A3 paysage (420 × 297 mm). Le cadre est adapté et le cartouche reste ancré à droite. Si un cadre personnalisé ne possède pas de variante unique adaptée, choisissez d’abord un cadre approprié.
