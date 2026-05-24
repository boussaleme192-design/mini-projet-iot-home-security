# Tests de sécurité — scénarios à exécuter

Tableau récapitulatif (à recopier dans le rapport / la soutenance). Toutes les commandes
sont à lancer depuis ta machine de développement, avec le serveur en marche.

> Suppose `API_KEY=esp32-shared-key-change-me-now` dans `.env`. Adapte si nécessaire.

## 1. Niveau réseau (Packet Tracer)

### T-N1 : Cloisonnement IoT → Admin
- **But** : vérifier que les capteurs ne peuvent pas pivoter vers la zone admin.
- **Procédure** : depuis `PIR-02`, `ping 192.168.30.10`.
- **Attendu** : 4× Request timed out. L'ASA logue `%ASA-4-106023 Deny ...`.

### T-N2 : Flux IoT → API autorisé
- **But** : valider que le flux nominal passe.
- **Procédure** : depuis `PIR-02`, `ping 192.168.20.10`.
- **Attendu** : 4× Reply.

### T-N3 : ARP poisoning entre IoT
- **But** : montrer que le port-security (sur les ports filaires hors AP) bloque les
  attaques L2 simples.
- **Procédure** : tenter d'ajouter un PC pirate sur Fa0/3 du Switch-IoT.
- **Attendu** : Port-security viole et place le port en `err-disabled`.

## 2. Niveau transport

### T-T1 : TLS bien actif
- **Procédure** :
  ```bash
  openssl s_client -connect localhost:5443 -showcerts </dev/null | head
  ```
- **Attendu** : présence d'un certificat valide avec `CN=intrusion-server.local`,
  négociation TLS 1.2+.

### T-T2 : HTTP en clair refusé
- **Procédure** :
  ```bash
  curl -v http://localhost:5443/  # noter http, pas https
  ```
- **Attendu** : connexion refusée ou erreur SSL (le serveur n'écoute qu'en HTTPS).

## 3. Niveau application

### T-A1 : API Key manquante
- **Procédure** :
  ```bash
  curl -k -X POST https://localhost:5443/api/alert \
      -H "Content-Type: application/json" \
      -d '{"sensor":"ESP1","event":"motion"}'
  ```
- **Attendu** : HTTP 401, `{"error":"invalid or missing API key"}`.

### T-A2 : API Key incorrecte
- **Procédure** : idem mais avec `-H "X-API-Key: not-the-right-key"`.
- **Attendu** : HTTP 401.

### T-A3 : API Key correcte
- **Procédure** :
  ```bash
  curl -k -X POST https://localhost:5443/api/alert \
      -H "Content-Type: application/json" \
      -H "X-API-Key: esp32-shared-key-change-me-now" \
      -d '{"sensor":"ESP1","location":"Salon","event":"motion","severity":"high"}'
  ```
- **Attendu** : HTTP 201, `{"status":"ok","sensor":"ESP1","event":"motion"}`. Une nouvelle
  ligne apparaît dans le dashboard.

### T-A4 : Authentification admin — mot de passe bcrypt
- **Procédure** :
  ```bash
  sqlite3 server/intrusion.db \
      "SELECT username, substr(password_hash, 1, 10) FROM users"
  ```
- **Attendu** : le hash commence par `$2b$12$` (bcrypt, coût 12). Aucun mot de passe
  jamais stocké en clair.

### T-A5 : Brute force admin
- **Procédure** : essayer 5 mauvais mots de passe consécutifs via `/login`.
- **Attendu** : chaque tentative renvoie "Identifiants invalides". Pas de fuite
  d'information (même message pour user inconnu et password faux).

### T-A6 : Session hijack (cookie)
- **Procédure** : inspecter le cookie `session` dans le navigateur après login.
- **Attendu** : flags `HttpOnly`, `Secure`, `SameSite=Lax` présents. Cookie illisible
  côté JS.

### T-A7 : SQL injection sur le login
- **Procédure** : login avec `username = admin' OR '1'='1` et un mot de passe quelconque.
- **Attendu** : "Identifiants invalides". La requête est paramétrée (`?` bindings), donc
  l'injection ne porte pas.

### T-A8 : XSS dans les alertes
- **Procédure** : envoyer une alerte avec un `sensor` contenant `<script>alert(1)</script>`.
- **Attendu** : la chaîne s'affiche échappée dans le dashboard (Jinja `{{ }}` échappe par
  défaut). Aucune popup.

## 4. Synthèse à inclure dans le rapport

| # | Test | Statut attendu | Mécanisme défensif |
|---|---|---|---|
| T-N1 | IoT → Admin bloqué | KO | ACL `deny ip any any` |
| T-N2 | IoT → API autorisé | OK | ACL `permit tcp ... eq 443` |
| T-T1 | TLS actif | OK | `ssl_context=(cert, key)` Flask |
| T-T2 | HTTP refusé | OK | Pas d'écoute sur port 80 |
| T-A1 | API sans clé | 401 | `require_api_key` decorator |
| T-A2 | API mauvaise clé | 401 | `secrets.compare_digest` |
| T-A3 | API bonne clé | 201 | — |
| T-A4 | Bcrypt actif | hash valide | `bcrypt.hashpw + checkpw` |
| T-A6 | Cookie sécurisé | flags présents | `SESSION_COOKIE_*` |
| T-A7 | SQLi neutralisée | erreur générique | requêtes paramétrées |
| T-A8 | XSS neutralisée | échappement | Jinja autoescape |
