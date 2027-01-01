#ifndef LUNYX_DIAG_H
#define LUNYX_DIAG_H

/* Passo 1 do diagnostico: lista de classes, campos e metodos de
 * Assembly-CSharp.dll e FP.ObjectModel.dll, gravada em /data/GoldHEN.
 *   lunyx_dump_<imagem>.txt   lista completa (grande)
 *   lunyx_candidates.txt      so os nomes de captura/guardar/vender (pequeno)
 * Um dump ja pronto nao e refeito: apague o arquivo para refazer.
 * Chamar na thread do worker, ja anexada ao IL2CPP. 'stop' vira 1 no unload. */
void lunyx_diag_run(volatile int *stop);

#endif
