# PROJET SYSTÈMES TEMPS RÉEL — AI SMART AIRPORT

## Page 1

REPUBLIQUE TUNISIENNE
                 Ministère de l'Enseignement Supérieur et de la Recherche Scientifique
                                        Université de Carthage
                   Institut National des Sciences Appliquées et de Technologie



                    PROJET SYSTÈMES TEMPS RÉEL
                                     AI SMART AIRPORT

              Gestion intelligente du trafic aérien et des flux de passagers
                    Groupes de 6 étudiants – Date limite : 1er décembre 2026

Sujet général
Le projet consiste à concevoir un système intelligent temps réel capable d’assister la gestion d’un
aéroport international simulé. Le système doit traiter simultanément les informations relatives aux
vols, aux avions, aux portes d’embarquement, aux ressources au sol et aux flux de passagers. Il reçoit
continuellement des événements et doit réagir dans des délais maîtrisés. L’intelligence artificielle est
utilisée pour prédire ou détecter des situations, tandis que la modélisation temps réel, la concurrence,
les sémaphores ou moniteurs, l’ordonnancement et la communication distribuée permettent de
transformer ces prédictions en décisions exécutables.

Le scénario de référence peut être le suivant : le vol TU701 devait arriver à 10 h 20 à la porte G12. À
10 h 05, le système reçoit un nouveau message indiquant un retard prévu de 20 minutes. Le vol
transporte 240 passagers, dont 35 doivent prendre une correspondance à 11 h 15. À 10 h 10, la porte
G12 devient indisponible et la file de contrôle de sécurité atteint 120 personnes. Le système doit
alors estimer le risque, rechercher une solution, protéger les ressources partagées et exécuter les
tâches dans les délais. Cet exemple sera utilisé pour illustrer les différentes étapes, mais chaque
groupe peut choisir une problématique différente.

Modélisation temps réel, concurrence et synchronisation
Le système devra être modélisé comme un ensemble de tâches concurrentes. Les étudiants pourront
utiliser des threads POSIX pour représenter la surveillance des vols, la surveillance des passagers,
l’acquisition des événements, l’exécution du modèle IA, la gestion des ressources et l’ordonnanceur.
Pour chaque tâche importante, le groupe devra identifier son rôle, son temps d’exécution estimé, sa
période lorsqu’elle est périodique, sa deadline et son niveau de criticité. Les étudiants devront
distinguer les tâches périodiques, sporadiques et apériodiques et montrer pourquoi certaines tâches
doivent être traitées plus rapidement que d’autres.

Exemple : une tâche de surveillance d’une zone de sécurité peut être exécutée toutes les 100 ms avec
une deadline de 100 ms ; une alerte critique peut être déclenchée de manière sporadique et devoir
                                                    1

---

## Page 2

REPUBLIQUE TUNISIENNE
                Ministère de l'Enseignement Supérieur et de la Recherche Scientifique
                                       Université de Carthage
                  Institut National des Sciences Appliquées et de Technologie



être traitée en moins de 50 ms ; l’analyse historique par IA peut avoir une contrainte beaucoup moins
forte. Le groupe devra expliquer comment ces tâches coexistent sans compromettre les contraintes
temps réel.

La concurrence devra obligatoirement faire intervenir des mécanismes de synchronisation. Les
sémaphores et/ou les moniteurs seront utilisés pour protéger les ressources partagées. Par exemple,
deux threads ne doivent jamais attribuer simultanément la même porte d’embarquement à deux vols.
Un sémaphore peut représenter le nombre de portes disponibles, tandis qu’un mécanisme de section
critique peut protéger la mise à jour de l’état d’une porte. Le groupe devra provoquer ou simuler une
situation de concurrence et montrer expérimentalement que la synchronisation évite une allocation
incohérente.

Ordonnancement temps réel et ordonnancement intelligent
Une partie essentielle du projet sera consacrée à l’ordonnancement des tâches temps réel. Les
étudiants devront modéliser plusieurs tâches représentatives du système aéroportuaire et étudier leur
exécution avec Rate Monotonic (RM), Deadline Monotonic (DM) et Earliest Deadline First (EDF).
Ils devront représenter l’exécution des tâches, vérifier le respect des deadlines et étudier ce qui se
produit lorsque la charge du système augmente. Par exemple, les tâches de surveillance des pistes, de
traitement des passagers et d’analyse d’événements peuvent avoir des périodes, temps d’exécution et
deadlines différents. Le groupe devra comparer les comportements obtenus avec les différentes
politiques d’ordonnancement.

Le projet devra ensuite introduire une dimension d’ordonnancement intelligent. Les prédictions
produites par l’IA pourront être utilisées pour adapter certaines décisions du système. Par exemple, si
le modèle estime à 90 % qu’un groupe de passagers risque de manquer une correspondance, le
système peut identifier cette situation comme prioritaire et adapter l’ordre de traitement de certaines
tâches. Les étudiants devront toutefois distinguer la prédiction probabiliste de l’IA et les garanties
déterministes du système temps réel : l’IA aide à décider, tandis que l’ordonnancement garantit les
contraintes temporelles définies par le système.

Intelligence artificielle et prise de décision
L’intelligence artificielle constitue le cœur du système. Chaque groupe devra intégrer au moins un
modèle de Machine Learning ou de Deep Learning permettant de prédire, détecter ou estimer une
situation utile. Le modèle pourra par exemple prédire le retard d’un vol, estimer le temps d’attente
d’une file de passagers, détecter une surcharge d’une zone, prédire le risque qu’une correspondance
soit manquée ou estimer la disponibilité future d’une ressource. Les données pourront être réelles
                                                   2

---

## Page 3

REPUBLIQUE TUNISIENNE
                 Ministère de l'Enseignement Supérieur et de la Recherche Scientifique
                                        Université de Carthage
                   Institut National des Sciences Appliquées et de Technologie



lorsqu’elles sont disponibles, ou générées artificiellement de manière cohérente. Le groupe devra
expliquer les données d’entrée, la sortie du modèle, le temps d’inférence et la manière dont la
prédiction intervient dans la décision temps réel.

Exemple : le modèle reçoit l’heure prévue du vol, le retard actuel, le nombre de passagers, la durée
prévue de traitement au sol et l’état des ressources. Il produit « retard estimé = 18 minutes » et «
risque de correspondance critique = 87 % ». Ces résultats deviennent alors des informations utilisées
par le système temps réel. L’IA ne doit donc pas rester isolée : elle doit réellement influencer une
décision du système.

Architecture distribuée
Le système devra comporter une petite architecture distribuée permettant de répartir les traitements
sur plusieurs processeurs ou nœuds. Un nœud pourra gérer les informations relatives aux vols, un
autre les passagers et un autre l’IA ou l’ordonnancement. Les composants devront échanger des
messages contenant au minimum l’événement, son origine, son horodatage et les informations
nécessaires à la décision. Par exemple, le nœud chargé des vols peut transmettre « TU701 – retard 20
min » au nœud décisionnel, qui actualise son état, lance éventuellement une prédiction et transmet
une nouvelle décision aux autres composants. Les étudiants pourront utiliser des sockets TCP/UDP
ou une technologie équivalente.

L’architecture peut également distinguer un traitement Edge et un traitement Cloud. Une décision
nécessitant une réponse très rapide pourra être exécutée localement sur un nœud Edge, tandis que
l’apprentissage ou l’analyse de grandes quantités de données historiques pourra être effectué sur une
infrastructure Cloud simulée. Cette distinction devra être justifiée par les contraintes de temps et non
ajoutée uniquement pour des raisons technologiques.

Milestone 1 – Cadrage, scénario et architecture
Le premier milestone consiste à transformer le problème général en un problème informatique précis.
Le groupe doit choisir une problématique, définir les entités manipulées, les événements, les
ressources, les entrées et les sorties, puis proposer l’architecture générale du système. Il doit
également identifier ce qui doit être traité immédiatement et ce qui peut être traité plus tard.

Exemple concret : le groupe choisit « gestion intelligente des correspondances ». Il définit les
données suivantes : identifiant du vol, heure prévue, heure estimée, nombre de passagers, nombre de
passagers en correspondance, heure du vol suivant, porte actuelle, portes disponibles et temps de
déplacement estimé. Pour TU701, les données peuvent être : arrivée prévue 10 h 20, arrivée estimée
                                                    3

---

## Page 4

REPUBLIQUE TUNISIENNE
                Ministère de l'Enseignement Supérieur et de la Recherche Scientifique
                                       Université de Carthage
                  Institut National des Sciences Appliquées et de Technologie



10 h 40, 240 passagers, 35 correspondances, prochain vol à 11 h 15. Le groupe peut alors définir
trois composants : un module « Flight Monitor » qui reçoit les événements, un module « AI Predictor
» qui estime le risque et un module « Decision/Scheduler » qui choisit l’action. À la fin du milestone,
les étudiants doivent pouvoir expliquer clairement le problème, dessiner l’architecture et exécuter au
moins un scénario simulé simple.

Milestone 2 – Données et modèle d’intelligence artificielle
Le deuxième milestone consiste à construire les données et à développer un premier modèle ML ou
DL. Le modèle doit répondre à une question concrète du système. Les étudiants doivent définir les
variables d’entrée, la variable à prédire, préparer les données, entraîner le modèle, le tester et
mesurer ses performances. Ils doivent également mesurer approximativement le temps nécessaire
pour produire une prédiction.

Exemple concret : le groupe veut prédire le risque qu’une correspondance soit manquée. Une ligne
de données peut contenir : retard du vol = 20 min, nombre de passagers en correspondance = 35,
temps restant avant le prochain vol = 35 min, distance entre les portes = 450 m, temps d’attente
sécurité = 12 min. La sortie peut être « risque = 0,87 ». Le groupe peut créer plusieurs milliers de
situations simulées avec les résultats connus « correspondance réussie » ou « correspondance
manquée », puis entraîner un modèle de classification. Lorsqu’un nouveau TU701 arrive, le modèle
reçoit les caractéristiques et produit une estimation. Le résultat attendu à ce milestone est un modèle
fonctionnel pouvant être appelé automatiquement par le programme.

Milestone 3 – Modélisation temps réel et threads POSIX
Le troisième milestone consiste à transformer le système en application concurrente temps réel. Les
différentes fonctions sont représentées par des tâches ou threads POSIX. Pour chaque tâche, les
étudiants doivent préciser son rôle, son temps d’exécution estimé, sa période lorsqu’elle est
périodique et sa deadline. Ils doivent distinguer les traitements critiques des traitements non
critiques.

Exemple concret : quatre threads sont créés. Le thread T1 surveille les vols toutes les 100 ms avec
une deadline de 100 ms. Le thread T2 surveille les files de passagers toutes les 500 ms avec une
deadline de 500 ms. Le thread T3 lance une prédiction IA lorsqu’un événement important arrive,
avec une deadline de 200 ms. Le thread T4 gère les décisions et ressources avec une deadline de 100
ms. À 10 h 05, l’événement « TU701 retardé » arrive. T1 le détecte, T3 lance la prédiction et T4
prépare la décision. Les étudiants doivent montrer que ces traitements peuvent se dérouler en
concurrence et mesurer les temps d’exécution.
                                                   4

---

## Page 5

REPUBLIQUE TUNISIENNE
                Ministère de l'Enseignement Supérieur et de la Recherche Scientifique
                                       Université de Carthage
                  Institut National des Sciences Appliquées et de Technologie



Milestone 4 – Sémaphores, moniteurs et accès concurrents
Le quatrième milestone consiste à gérer correctement les ressources partagées. Les étudiants doivent
identifier les situations dans lesquelles plusieurs threads peuvent accéder simultanément à une même
ressource et utiliser des sémaphores ou des moniteurs pour empêcher les conflits.

Exemple concret : les portes G12, G15 et G18 sont disponibles. Deux événements arrivent presque
simultanément : TU701 demande une nouvelle porte et TU702 demande également une porte. Deux
threads différents commencent la recherche. Sans synchronisation, les deux threads pourraient
sélectionner G15 avant que son état soit mis à jour. Avec un sémaphore protégeant la réservation, le
premier thread réserve G15, puis le second constate que G15 est occupée et choisit G18. Le groupe
doit montrer expérimentalement le problème sans synchronisation puis le comportement correct avec
synchronisation. Un deuxième exemple peut utiliser un sémaphore compteur représentant cinq bus
disponibles pour transporter les passagers.

Milestone 5 – Ordonnancement RM, DM et EDF
Le cinquième milestone est consacré à l’ordonnancement temps réel. Le groupe doit prendre les
tâches précédemment définies et étudier leur exécution avec RM, DM et EDF. Il doit construire un
exemple suffisamment simple pour être analysé manuellement puis le reproduire dans le programme.
L’objectif est de vérifier les deadlines et d’observer l’effet de la charge.

Exemple concret : considérons trois tâches. T1 surveille les événements critiques avec une période
de 20 ms et un temps d’exécution de 5 ms. T2 analyse les files de passagers avec une période de 50
ms et un temps d’exécution de 10 ms. T3 réalise une analyse IA périodique avec une période de 100
ms et un temps d’exécution de 20 ms. Avec RM, T1 reçoit la priorité la plus élevée car sa période est
la plus courte. Avec EDF, l’ordre dépend des deadlines absolues. Les étudiants doivent construire un
diagramme temporel, calculer les temps d’exécution et identifier les éventuels dépassements. Ils
doivent ensuite augmenter la charge, par exemple en ajoutant plusieurs événements simultanés, et
observer le comportement.

Milestone 6 – Ordonnancement intelligent basé sur l’IA
Le sixième milestone consiste à relier réellement l’intelligence artificielle à l’ordonnancement. Le
système ne doit plus seulement appliquer une politique fixe : il doit utiliser une information
prédictive pour adapter certaines décisions, tout en conservant les garanties temps réel.



                                                   5

---

## Page 6

REPUBLIQUE TUNISIENNE
                Ministère de l'Enseignement Supérieur et de la Recherche Scientifique
                                       Université de Carthage
                  Institut National des Sciences Appliquées et de Technologie



Exemple concret : trois situations arrivent simultanément. Le vol TU701 présente un risque de
correspondance manquée de 87 %, le vol TU702 un risque de 20 % et le vol TU703 un risque de 65
%. Le module IA transmet ces informations au module décisionnel. Le système peut alors identifier
TU701 comme situation prioritaire et déclencher plus rapidement certaines tâches associées :
recherche d’une porte, calcul du chemin passager et notification. Les étudiants doivent comparer
deux exécutions : une exécution avec priorités fixes et une exécution dans laquelle les informations
IA influencent la décision. Ils doivent mesurer l’effet sur les temps de réponse, sans confondre «
priorité intelligente » et garantie de deadline.

Milestone 7 – Distribution et communication entre nœuds
Le septième milestone consiste à distribuer le système sur plusieurs processus, processeurs ou
machines. Le groupe doit choisir une architecture simple mais réelle. Les nœuds doivent échanger
des messages et conserver un état cohérent du scénario.

Exemple concret : le nœud A gère les vols et reçoit « TU701 retard = 20 min ». Il transmet
l’événement au nœud B qui exécute le modèle IA. B retourne « risque correspondance = 87 % ». Le
nœud C, responsable de l’ordonnancement, reçoit cette information et décide de traiter la situation
comme prioritaire. Il envoie ensuite au nœud A une demande de recherche de porte et au nœud
passagers une demande de traitement du groupe concerné. Chaque message doit comporter un
identifiant, un type d’événement et un horodatage. Les étudiants doivent mesurer le temps de
communication et observer l’effet d’une augmentation du nombre de messages.

Milestone 8 – Intégration complète et scénarios de charge
Le huitième milestone consiste à réunir toutes les parties dans une démonstration unique. Le système
doit fonctionner de bout en bout : événement, traitement concurrent, prédiction IA, synchronisation,
ordonnancement, communication et décision. Le groupe doit également tester des situations
normales et des situations de surcharge.

Exemple concret : à 10 h 05, TU701 est retardé. À 10 h 06, G12 devient indisponible. À 10 h 07, une
file de 120 passagers est détectée. À 10 h 08, l’IA estime le risque de correspondance à 87 %.
Plusieurs threads se réveillent, mais les ressources sont protégées par des sémaphores.
L’ordonnanceur sélectionne les tâches selon la politique choisie. Le nœud décisionnel sélectionne
G15 et déclenche les traitements nécessaires. Le groupe doit afficher la chronologie des événements
et mesurer le temps entre l’événement initial et la décision finale.


                                                   6

---

## Page 7

REPUBLIQUE TUNISIENNE
                 Ministère de l'Enseignement Supérieur et de la Recherche Scientifique
                                        Université de Carthage
                   Institut National des Sciences Appliquées et de Technologie



Milestone final – Validation et démonstration du 1er décembre 2026
La dernière étape consiste à valider le système complet et à préparer la démonstration finale. Le
groupe doit présenter son architecture, son modèle IA, sa modélisation temps réel, les threads, les
mécanismes de synchronisation, les résultats RM/DM/EDF, l’ordonnancement intelligent et la
communication distribuée. Il doit également fournir des mesures expérimentales et discuter les
limites du système.

Exemple de démonstration finale : le professeur déclenche un retard de 25 minutes sur TU701,
rend G12 indisponible et augmente artificiellement la file de sécurité à 150 personnes. Le système
reçoit les événements, l’IA calcule le risque, les threads réagissent en parallèle, le sémaphore protège
la réservation d’une nouvelle porte, l’ordonnanceur traite les tâches selon la politique choisie et le
système affiche la décision finale. Les étudiants doivent pouvoir répondre à des questions telles que :
quelle tâche était critique ? Quelle était sa deadline ? Pourquoi cette tâche a-t-elle été exécutée avant
une autre ? Quelle ressource était protégée par le sémaphore ? Quel a été le temps de réponse ? Que
se passe-t-il si le nombre d’événements double ?

Liberté entre les groupes
Les six étudiants travaillent sur un seul système intégré, mais les groupes peuvent choisir des
problématiques différentes : prédiction des retards, affectation intelligente des portes, gestion des
files de passagers, gestion des correspondances, allocation des ressources au sol ou ordonnancement
intelligent des opérations. Les exemples précédents constituent un guide pédagogique et non une
solution imposée. Chaque groupe devra proposer son propre scénario, ses propres données, son
modèle IA et ses propres tâches temps réel, tout en conservant les concepts essentiels du projet.

Livrables
Le groupe remettra un rapport technique, le code source documenté, les données ou générateurs de
données utilisés, le modèle IA, les résultats expérimentaux et une démonstration complète. Le
rapport devra notamment présenter les choix de modélisation temps réel, les paramètres des tâches,
les mécanismes de synchronisation, l’étude RM/DM/EDF, l’utilisation de l’IA dans la décision,
l’architecture distribuée et les mesures de performance. La remise finale est fixée au 1er décembre
2026.




                                                    7
