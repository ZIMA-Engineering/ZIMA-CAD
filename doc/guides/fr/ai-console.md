# Console IA

Cliquez sur **IA** dans la barre principale ou saisissez `ai` dans la console (Ctrl+Maj+C). Entrée envoie le message, Maj+Entrée insère un saut de ligne. Vérifiez le texte et les références avant envoi. Le fournisseur reçoit le texte et les données de sélection. Le son reste local. L’écriture est limitée au répertoire de travail et à ses sous-répertoires. Les catalogues restent protégés.

## Connexion et autorisations

Choisissez Codex et les autorisations dans les paramètres de l’IA. Connectez-vous et vérifiez le fournisseur. Par défaut, vous confirmez chaque modification.

## Dictée

Configurez whisper-cli et un modèle en local. Lancez puis arrêtez la dictée et corrigez le texte. L’enregistrement s’arrête après 90 secondes.

## Références géométriques

Dans une pièce ou un assemblage, activez le pointage 3D. Passez d’un candidat à l’autre par clic droit et sélectionnez par clic gauche. Répétez pour joindre jusqu’à 16 références.

## Client MCP externe

Configurez l’assistant externe pour lancer `zima-cad-cli` en local avec `--mcp`. Il utilise un espace de travail distinct. Pour examiner une pièce, ajoutez `--mcp-document` suivi du chemin du fichier. N’autorisez l’écriture que pour un projet de confiance avec `--mcp-write` et `--working-directory` suivi du chemin du projet. Les modifications sont alors exécutées sans confirmation individuelle. Les catalogues restent protégés.
