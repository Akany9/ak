# Ce que chaque conteneur renferme au début de la partie, ancre par ancre, et où on le trouve. DÉCLARÉ : d'après les listes données par l'auteur du jeu, aucune dotation réelle n'est affirmée.
# Entrée : identifiant d'une arme (coeur/data/armes.json) ou d'un objet (conteneurs.EFFETS) ; « @long », « @poing » : arme de la faction qui tient le lieu ; « » : vide.
# est, ouest : camp déduit des armes de la faction (7,62 × 39 et 5,45 × 39, ou 7,62 × 51 et 5,56 × 45) ; defaut : autres époques.
GARNITURES = {
    'caisse_armes': dict(est=['akm', 'akms', 'svd_dragunov', 'akm'], ouest=['r1_fal', 'hk_g3a3', 'r1_fal', 'r1_fal'], defaut=['@long', '@long', '@long', '']),
    'boite_munitions': dict(est=['pile_762x39', 'pile_bandes'], ouest=['pile_cartons', 'pile_9x19'], defaut=['pile_cartons', 'pile_cartons']),
    'caisse_explosifs': dict(est=['grenade_f1', 'grenade_f1', 'charge_sacoche', 'fumigene', 'grenade_f1', 'bombe_tuyau'], ouest=['grenade_m67', 'grenade_m67', 'charge_sacoche', 'fumigene', 'grenade_m67', 'fumigene'], defaut=['grenade_f1', 'grenade_f1', 'charge_sacoche', 'fumigene', 'grenade_f1', '']),
    'caisse_rpg7': dict(est=['rpg7', 'roquette', 'roquette', 'roquette', 'roquette']),
    'cantine': dict(est=['makarov', 'trousse', 'ration', 'jumelles', 'papiers', 'boite_9x19'], ouest=['browning_hp', 'trousse', 'ration', 'jumelles', 'papiers', 'boite_9x19'], defaut=['@poing', 'trousse', 'ration', 'jumelles', 'papiers', 'boite_cartouches']),
    'casier': dict(est=['akm', 'makarov', 'boite_762x39', 'casque', 'uniforme', 'gilet'], ouest=['r1_fal', 'browning_hp', 'boite_cartouches', 'casque', 'uniforme', 'gilet'], defaut=['@long', '@poing', 'boite_cartouches', 'casque', 'uniforme', 'gilet']),
    'ratelier': dict(est=['akm', 'sks_45', 'akm', 'akms', '', 'akm'], ouest=['r4_galil', 'r1_fal', 'r1_fal', 'r4_galil', '', 'r1_fal'], defaut=['@long', '@long', '', '@long', '@long', '']),
    'coffre_fort': dict(defaut=['m1911a1', 'skorpion_vz61', 'codes_radio', 'papiers', 'mallette_diamants', 'liasses']),
}
LIEUX = {   # rôle de la structure → conteneurs ; « planque » : quelques bâtiments civils où l'on peut entrer
    'qg': ['coffre_fort', 'ratelier', 'cantine', 'caisse_armes'],
    'caserne': ['casier', 'casier', 'ratelier', 'cantine', 'cantine'],
    'depot': ['caisse_armes', 'caisse_armes', 'boite_munitions', 'boite_munitions', 'caisse_explosifs', 'caisse_rpg7'],
    'avant_poste': ['ratelier', 'boite_munitions', 'caisse_explosifs', 'cantine'],
    'planque': ['caisse_armes', 'boite_munitions', 'caisse_explosifs', 'caisse_rpg7'],
}
DEPUIS = 1965   # époque la plus ancienne où ces conteneurs apparaissent : le Skorpion, le R1 et le SVD n'existent pas avant (DÉCLARÉ)
CAMPS = {       # arme de la faction → contenu de ses conteneurs
    'est': ['akm', 'akms', 'ak74', 'type_56', 'vz_58', 'sks_45', 'rpd', 'pkm', 'svd_dragunov'],
    'ouest': ['m16a2', 'r1_fal', 'r4_galil', 'hk_g3a3', 'm60', 'ss77', 'mg42_59', 'uzi'],
}
