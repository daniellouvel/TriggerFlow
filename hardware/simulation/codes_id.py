# Codes ID des cartes capteur : fenetres de mesure au pire cas sur l'ADS7828 (reference interne 2,5 V, 12 bits).
# Ligne ID de la carte principale : R14 10 k vers +3V3, R1 de la carte fille vers GND, R11 1 k en serie vers l'ADC.
codes = [('contact sec', 0), ('laser', 220), ('barriere IR', 510), ('lumiere', 910), ('audio', 1500), ('piezo', 2200),
         ('PIR', 3000), ('emetteur IR', 4300), ('module', 6200), ('module 2', 8200), ('micro module', 12000), ('Hall', 18000)]
R14 = 10000.0
TOL_R = 0.014      # 1 % + 0,4 % de derive en temperature (100 ppm/K sur 40 K)
VCC = (3.235, 3.3, 3.365)   # AMS1117-3.3 sur toute la plage
VREF = (2.475 * 0.9985, 2.5, 2.525 * 1.0015)  # reference interne +-1 % et derive
ERR_LSB = 6        # decalage, gain et non-linearite de l'ADC
VGND = (0.0, 0.006)  # chute dans la masse du cable (42 mA au plus)
def code(v, vref):
    return max(0, min(4095, v / vref * 4096))
lignes = []
for nom, r in codes:
    def tension(vcc, r1, r14, vg):
        return vcc * r1 / (r1 + r14) + vg
    nominal = code(tension(VCC[1], r, R14, 0.003), VREF[1])
    vmin = tension(VCC[0], r * (1 - TOL_R), R14 * (1 + TOL_R), VGND[0])
    vmax = tension(VCC[2], r * (1 + TOL_R), R14 * (1 - TOL_R), VGND[1])
    cmin = code(vmin, VREF[2]) - ERR_LSB
    cmax = code(vmax, VREF[0]) + ERR_LSB
    lignes.append((nom, r, nominal, max(0, cmin), min(4095, cmax)))
print('%-14s %7s %8s %8s %8s %8s' % ('carte', 'R1', 'nominal', 'min', 'max', 'ecart'))
for i, (nom, r, n, a, b) in enumerate(lignes):
    ecart = (lignes[i + 1][3] - b) if i + 1 < len(lignes) else (4095 - b)
    print('%-14s %7d %8.0f %8.0f %8.0f %8.0f' % (nom, r, n, a, b, ecart))
print('ligne ouverte (pas de capteur) : 4095 (ADC sature, 3,3 V > 2,5 V)')
print('seuils de decision proposes (milieu des ecarts) :')
for i in range(len(lignes) - 1):
    print('  %s / %s : %d' % (lignes[i][0], lignes[i + 1][0], round((lignes[i][4] + lignes[i + 1][3]) / 2)))
print('  %s / ligne ouverte : %d' % (lignes[-1][0], round((lignes[-1][4] + 4095) / 2)))
