# Lecture des fichiers .raw de LTspice (binaire, simulations a pas multiples) et trace en PNG avec pycairo.
import struct, sys, cairo

def lire_raw(chemin):
    data = open(chemin, 'rb').read()
    i = data.find('Binary:\n'.encode('utf-16-le'))
    entete = data[:i].decode('utf-16-le')
    lignes = entete.splitlines()
    nvar = int([l for l in lignes if l.startswith('No. Variables:')][0].split(':')[1])
    npts = int([l for l in lignes if l.startswith('No. Points:')][0].split(':')[1])
    noms = []
    k = lignes.index('Variables:')
    for l in lignes[k + 1:k + 1 + nvar]:
        noms.append(l.split('\t')[2])
    corps = data[i + len('Binary:\n'.encode('utf-16-le')):]
    taille = 8 + 4 * (nvar - 1)
    cols = {n: [] for n in noms}
    for p in range(npts):
        off = p * taille
        t = struct.unpack_from('<d', corps, off)[0]
        if noms[0] == 'time':
            t = abs(t)
        vals = struct.unpack_from('<%df' % (nvar - 1), corps, off + 8)
        cols[noms[0]].append(t)
        for n, v in zip(noms[1:], vals):
            cols[n].append(v)
    # decoupage par pas : le temps repart a zero
    t = cols[noms[0]]
    debuts = [0] + [j for j in range(1, len(t)) if t[j] < t[j - 1]]
    fins = debuts[1:] + [len(t)]
    pas = []
    for a, b in zip(debuts, fins):
        pas.append({n: c[a:b] for n, c in cols.items()})
    return pas

COULEURS = [(0.12, 0.47, 0.71), (0.84, 0.15, 0.16), (0.17, 0.63, 0.17), (1.0, 0.5, 0.05), (0.58, 0.40, 0.74), (0.55, 0.34, 0.29)]

def tracer(fichier, titre, courbes, xlabel, ylabel, xmin, xmax, echx=1.0, echy=1.0, ymin=None, ymax=None):
    W, H, ml, mr, mt, mb = 900, 420, 70, 220, 40, 50
    surf = cairo.ImageSurface(cairo.FORMAT_RGB24, W, H)
    c = cairo.Context(surf)
    c.set_source_rgb(1, 1, 1); c.paint()
    pts = []
    for (lab, xs, ys) in courbes:
        sel = [(x * echx, y * echy) for x, y in zip(xs, ys) if xmin <= x * echx <= xmax]
        pts.append((lab, sel))
    allv = [y for _, s in pts for _, y in s]
    y0 = min(allv) if ymin is None else ymin
    y1 = max(allv) if ymax is None else ymax
    if y1 == y0: y1 = y0 + 1
    marge = (y1 - y0) * 0.05; y0 -= marge; y1 += marge
    X = lambda x: ml + (x - xmin) / (xmax - xmin) * (W - ml - mr)
    Y = lambda y: H - mb - (y - y0) / (y1 - y0) * (H - mt - mb)
    c.set_source_rgb(0.85, 0.85, 0.85); c.set_line_width(1)
    c.select_font_face('Sans'); c.set_font_size(12)
    for k in range(6):
        gx = xmin + k * (xmax - xmin) / 5; gy = y0 + k * (y1 - y0) / 5
        c.move_to(X(gx), mt); c.line_to(X(gx), H - mb); c.stroke()
        c.move_to(ml, Y(gy)); c.line_to(W - mr, Y(gy)); c.stroke()
        c.set_source_rgb(0.2, 0.2, 0.2)
        c.move_to(X(gx) - 15, H - mb + 18); c.show_text('%.3g' % gx)
        c.move_to(8, Y(gy) + 4); c.show_text('%.3g' % gy)
        c.set_source_rgb(0.85, 0.85, 0.85)
    c.set_source_rgb(0, 0, 0); c.rectangle(ml, mt, W - ml - mr, H - mt - mb); c.stroke()
    c.set_font_size(15); c.move_to(ml, 25); c.show_text(titre)
    c.set_font_size(12); c.move_to((W - mr) / 2, H - 10); c.show_text(xlabel)
    c.move_to(8, mt - 8); c.show_text(ylabel)
    for k, (lab, s) in enumerate(pts):
        col = COULEURS[k % len(COULEURS)]
        c.set_source_rgb(*col); c.set_line_width(2)
        for j, (x, y) in enumerate(s):
            (c.move_to if j == 0 else c.line_to)(X(x), Y(min(max(y, y0), y1)))
        c.stroke()
        c.move_to(W - mr + 15, mt + 20 + 22 * k); c.line_to(W - mr + 40, mt + 20 + 22 * k); c.stroke()
        c.set_source_rgb(0, 0, 0); c.move_to(W - mr + 45, mt + 24 + 22 * k); c.show_text(lab)
    surf.write_to_png(fichier)

if __name__ == '__main__':
    v = lire_raw('vanne.raw')
    # ordre des pas : Lv (20m, 60m, 150m) pour clamp=0 puis clamp=1
    L = ['20 mH', '60 mH', '150 mH']
    cour = []
    for k in (0, 1, 2):
        cour.append(('%s diode seule' % L[k], v[k]['time'], v[k]['I(L1)']))
    for k in (3, 4, 5):
        cour.append(('%s avec TVS' % L[k - 3], v[k]['time'], v[k]['I(L1)']))
    tracer('vanne_courant.png', 'Vanne : courant de bobine a la coupure (t = 31 ms)', cour, 'temps (ms)', 'courant (A)', 29, 46, echx=1000)
    tracer('vanne_tension_drain.png', 'Vanne : tension du drain de Q91 a la coupure (60 mH)', [
        ('diode seule', v[1]['time'], v[1]['V(drain)']), ('avec TVS', v[4]['time'], v[4]['V(drain)']),
        ], 'temps (ms)', 'tension (V)', 30.5, 34, echx=1000)
    tracer('vanne_ouverture.png', 'Vanne : montee du courant a l\'ouverture (t = 1 ms)', [
        (L[k], v[k]['time'], v[k]['I(L1)']) for k in (0, 1, 2)], 'temps (ms)', 'courant (A)', 0, 25, echx=1000)
    t = lire_raw('photo_tia_tran.raw')
    tracer('photo_tia_front.png', 'Carte Photo : reponse a un front de lumiere de 10 uA', [
        ('Cd = %s' % c, t[k]['time'], t[k]['V(out)']) for k, c in enumerate(['40 pF', '70 pF', '100 pF'])],
        'temps (us)', 'sortie (V)', 19.5, 23, echx=1e6)
    e = lire_raw('entree_latence.raw')
    noms = ['cas 1 : module numerique, G=1', 'cas 2 : Photo 10 uA, G=4', 'cas 3 : Photo 50 mV, G=16']
    tracer('entree_latence.png', 'Entree capteur : sortie vers le GPIO (front capteur a t = 1 us)', [
        (noms[k], e[k]['time'], e[k]['V(gpio)']) for k in (0, 1, 2)], 'temps (us)', 'GPIO (V)', 0.8, 2.2, echx=1e6)
    tracer('entree_pga.png', 'Entree capteur : sortie du PGA', [
        (noms[k], e[k]['time'], e[k]['V(pga)']) for k in (0, 1, 2)], 'temps (us)', 'PGA (V)', 0.8, 2.2, echx=1e6)
    print('ok')
