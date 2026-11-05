# Courbes de la carte Audio : montage actuel et variante R12 vers VMID.
from tracer import lire_raw, tracer
a = lire_raw('audio.raw')
b = lire_raw('audio_r12_vmid.raw')
tracer('audio_entree_u1b.png', 'Carte Audio, choc de piezo : entree + de U1B', [
    ('actuel (R12 vers GND)', a[2]['time'], a[2]['V(inb)']),
    ('propose (R12 vers VMID)', b[2]['time'], b[2]['V(inb)']),
    ], 'temps (ms)', 'tension (V)', 1.5, 12, echx=1e3)
tracer('audio_sortie.png', 'Carte Audio, claquement de mains (100 mV, 1 kHz, 5 ms) : sortie SENS', [
    ('actuel (R12 vers GND)', a[1]['time'], a[1]['V(sens)']),
    ('propose (R12 vers VMID)', b[1]['time'], b[1]['V(sens)']),
    ], 'temps (ms)', 'SENS (V)', 1.5, 20, echx=1e3)
print('ok')
