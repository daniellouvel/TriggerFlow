# Courbes des simulations complementaires de l'entree capteur.
from tracer import lire_raw, tracer
b = lire_raw('entree_bruit.raw')
tracer('entree_bruit_gpio.png', 'Entree : front lent et bruite (30 mV), sortie vers le GPIO', [
    ('sans hysteresis (R20 retiree)', b[0]['time'], b[0]['V(gpio)']),
    ('avec hysteresis (carte actuelle)', b[1]['time'], [v - 0.05 for v in b[1]['V(gpio)']]),
    ], 'temps (us)', 'GPIO (V)', 100, 125, echx=1e6)
tracer('entree_bruit_signal.png', 'Entree : signal du PGA et seuil (0,8 V)', [
    ('sortie du PGA', b[1]['time'], b[1]['V(pga)']),
    ('entree + du comparateur', b[1]['time'], b[1]['V(inp)']),
    ('seuil (entree -)', b[1]['time'], b[1]['V(inn)']),
    ], 'temps (us)', 'tension (V)', 100, 125, echx=1e6)
s = lire_raw('entree_surtension.raw')
x = 'Vf'
tracer('entree_surtension_pga.png', 'Entree : tension a l\'entree du PGA selon la tension sur SENS', [
    ('source franche (1 ohm)', s[0][x], s[0]['V(clamp)']),
    ('source 100 ohm (carte fille)', s[1][x], s[1]['V(clamp)']),
    ], 'tension appliquee sur SENS (V)', 'entree du PGA (V)', -12, 15)
tracer('entree_surtension_tvs.png', 'Entree : courant dans la TVS D14 selon la tension sur SENS', [
    ('source franche (1 ohm)', s[0][x], [abs(v) for v in s[0]['I(Dz1)']]),
    ('source 100 ohm (carte fille)', s[1][x], [abs(v) for v in s[1]['I(Dz1)']]),
    ], 'tension appliquee sur SENS (V)', 'courant (A)', -12, 15, ymin=0, ymax=0.2)
t = lire_raw('entree_seuil.raw')
tracer('entree_seuil.png', 'Changement de seuil 0,5 -> 1,65 V (filtre R13 1 k / C11 100 nF)', [
    ('sortie du DAC', t[0]['time'], t[0]['V(dac)']),
    ('seuil vu par le comparateur', t[0]['time'], t[0]['V(inn)']),
    ], 'temps (ms)', 'tension (V)', 0, 1.5, echx=1e3)
print('ok')
