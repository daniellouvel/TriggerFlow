# Courbes : sortie flash, maintien PWM des vannes, mise sous tension.
from tracer import lire_raw, tracer
f = lire_raw('flash_sortie.raw')
tracer('flash_sortie.png', 'Sortie flash : de l\'ordre du GPIO au contact du flash (retard opto typique)', [
    ('GPIO (ordre)', f[0]['time'], f[0]['V(gpio)']),
    ('sortie de l\'opto', f[0]['time'], f[0]['V(vo)']),
    ('grille du 2N7002', f[0]['time'], f[0]['V(gate)']),
    ('contact du flash', f[0]['time'], f[0]['V(fl)']),
    ], 'temps (us)', 'tension (V)', 0.95, 1.25, echx=1e6)
p = lire_raw('vanne_pwm.raw')
# ordre des pas : f (1k, 5k, 20k) pour clamp=0 puis clamp=1
tracer('vanne_pwm.png', 'Vanne 60 mH : maintien en PWM 5 kHz, 50 % apres 20 ms', [
    ('diode seule (TVS pontee)', p[1]['time'], p[1]['I(L1)']),
    ('avec TVS (carte actuelle)', p[4]['time'], p[4]['I(L1)']),
    ], 'temps (ms)', 'courant (A)', 0, 40, echx=1e3)
d = lire_raw('demarrage.raw')
tracer('demarrage.png', 'Mise sous tension avec un bloc 12 V lent (montee en 50 ms)', [
    ('+12V', d[2]['time'], d[2]['V(p12)']),
    ('+5V', d[2]['time'], d[2]['V(p5)']),
    ('3V3_MCU', d[2]['time'], d[2]['V(v3mcu)']),
    ('EN de l\'ESP32', d[2]['time'], d[2]['V(en)']),
    ], 'temps (ms)', 'tension (V)', 0, 80, echx=1e3)
print('ok')
