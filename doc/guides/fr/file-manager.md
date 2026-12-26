# Gestionnaire de fichiers

Dans la liste des fichiers, faites un clic droit sur une pièce `.prtz` et choisissez **Ouvrir**. Un double-clic sur son nom produit le même effet. Si la pièce est déjà ouverte, son onglet s’active et conserve les modifications non enregistrées.

## Répertoire de travail

La maison ramène à l’accueil. Le dossier avec une flèche définit le répertoire affiché comme répertoire de travail.

## Choisir un dossier

Cliquez sur P-102 pour voir son contenu. La dernière icône de l’en-tête réaffiche toute la source et sélectionne le répertoire de travail.

## Catalogues

Cliquez sur le titre pour réduire ou développer la liste sous l’arborescence.

## Bibliothèques de fabricants

**Ajouter depuis le catalogue…** installe toute l’arborescence ITEM ou HIWIN avec les modèles, les aperçus et les liens. **Mettre à jour ce dossier…** remplace les pièces révisées du catalogue sans sauvegarder vos modifications des originaux. Enregistrez les variantes sous un autre nom. Vos fichiers ajoutés restent en local.

## Renommer ensemble des fichiers liés

Cochez au moins deux fichiers (.prtz, .asmz, .drwz ou .toolz) dans un même dossier. Cliquez sur **Renommer en lot…** dans la barre du bas ou dans le menu contextuel d’une ligne cochée. Sélectionnez un dossier parent contenant les assemblages et les dessins associés. Les documents fermés hors de ce dossier sont exclus de la recherche.

Dans `ZE0026-0100-0001`, sélectionnez `01` aux positions 8 et 9 et remplacez ces caractères par `02`. Les suffixes `0001` et `0002` restent inchangés. Pour une série, indiquez le premier nombre et le pas. Vérifiez l’aperçu et les dessins de même nom, gardez la sauvegarde activée, cliquez sur **Vérifier les liens** puis sur **OK**.

## Restaurer un dossier sauvegardé

Faites un clic droit sur le dossier et choisissez **Historique des versions…**. Sélectionnez une date puis un fichier, un sous-dossier ou le dossier entier. Vérifiez la destination et la liste des modifications. **OK** crée les éléments manquants et remplace les fichiers indiqués. Les autres fichiers restent en place. Fermez les documents concernés. Pour conserver l’état actuel, utilisez **Sauvegarder le dossier…** avant la restauration.

## Sauvegarder les sources personnelles par SFTP

Dans les paramètres globaux, ouvrez les sauvegardes. Choisissez **SFTP · Copie de fichiers**, un dossier cible et des sources aux noms de dossier distincts. Vérifiez le serveur dans le fichier SSH known_hosts. La sauvegarde utilise le fichier de clé ou l’agent SSH. En cas d’échec, saisissez le mot de passe du serveur pour cette exécution seulement. Chaque source dispose de son propre dossier lisible. ZC compare la taille et la date de modification, ignore les liens symboliques et conserve les fichiers supprimés localement. Les fichiers remplacés n’ont pas d’historique.

## Convertir des plans en PDF

Dans le menu contextuel du dossier, choisissez **PS2PDF**. ZIMA-CAD propose les fichiers PS, EPS et PLT contenant du PostScript. Ghostscript est requis. Sélectionnez le dossier cible et les sources.

Si le PDF existe, la ligne est grisée. Cochez **Écraser les PDF existants des fichiers sélectionnés**, vérifiez les avertissements et cliquez sur **OK**. Sélectionnez une seule source par PDF. Après un changement de dossier, autorisez à nouveau le remplacement. Si la conversion échoue, le PDF initial est conservé.

![Convertir des plans en PDF](../images/fr/ps2pdf.png)

## Essayer le PDM

Utilisez uniquement des données fictives dans l’onglet **PDM**. La démonstration est locale. Toute personne utilisant cet ordinateur peut choisir l’une des quatre identités simulées.

Avec le profil Eva, confiez une tâche à Jan en précisant le dossier et la plage de numéros. Passez au profil Jan et répondez sur la fiche. Après la remise, commentez la version concernée. Filtrez les tâches par responsable et par état.

![Essayer le PDM](../images/fr/pdm.png)
