/*
 * Simule un programme .tfprog sur le moteur réel, avec le HAL simulé
 * (hal/mock). Aucun matériel. Sert à voir quelles sorties partent, et à
 * quel instant, pour un fichier exporté par l'éditeur.
 *
 * Ce n'est pas une copie du moteur : on appelle les mêmes fonctions que
 * les tests (tf_compile_program, scheduler_*). Voir CLAUDE.md racine,
 * « No software simulation of the controller ».
 *
 * Usage : simulate <programme.tfprog>
 */
#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_FILE (64 * 1024)
#define MAX_STEPS 100000

static char *read_file(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char *buf = malloc(MAX_FILE);
    if (!buf) { fclose(f); return NULL; }
    size_t n = fread(buf, 1, MAX_FILE - 1, f);
    fclose(f);
    buf[n] = '\0';
    *out_len = n;
    return buf;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: %s <programme.tfprog>\n", argv[0]);
        return 2;
    }

    size_t len = 0;
    char *json = read_file(argv[1], &len);
    if (!json) {
        fprintf(stderr, "lecture impossible : %s\n", argv[1]);
        return 2;
    }

    NodeIR nodes[TF_MAX_NODES];
    Graph g;
    Scheduler s;
    uint16_t start = 0;
    memset(&g, 0, sizeof(g));
    mock_hal_reset();

    tf_compile_result_t res = tf_compile_program(json, len, nodes, TF_MAX_NODES, &g, &start);
    if (res.status != TF_COMPILE_OK) {
        printf("REJET : compilation échouée (statut %d, noeud %d)\n", (int)res.status, (int)res.node_index);
        free(json);
        return 1;
    }
    printf("compilé : %u noeuds, %u canaux\n", (unsigned)g.node_count, (unsigned)g.channel_count);

    scheduler_init(&s, &g);
    scheduler_start(&s, start);

    /* Avance le temps jusqu'à chaque prochain réveil prévu, comme le ferait
     * l'alarme GPTimer sur la carte. Borné pour ne jamais boucler. */
    uint32_t wake = 0;
    int steps = 0;
    while (steps < MAX_STEPS && scheduler_next_wakeup(&s, &wake)) {
        uint32_t now = hal_now_ticks();
        if (wake > now) mock_hal_advance_time(wake - now);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        steps++;
    }

    printf("\nsorties impulsionnelles (instant en µs depuis START) :\n");
    int n = mock_hal_pulse_count();
    if (n == 0) printf("  (aucune)\n");
    for (int i = 0; i < n; i++) {
        const MockPulseEvent *p = mock_hal_pulse(i);
        printf("  %10u µs  %-14s  largeur %u µs\n",
               (unsigned)p->issued_at_tick,
               g.channel_names[p->channel],
               (unsigned)p->width_ticks);
    }

    printf("\ncontextes encore actifs à la fin : %d\n", scheduler_active_context_count(&s));
    printf("temps simulé : %u µs\n", (unsigned)hal_now_ticks());

    free(json);
    return 0;
}
