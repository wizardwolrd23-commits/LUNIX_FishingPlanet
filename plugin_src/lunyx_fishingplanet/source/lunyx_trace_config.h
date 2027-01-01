#ifndef LUNYX_TRACE_CONFIG_H
#define LUNYX_TRACE_CONFIG_H

/* Lista de metodos que o logger registra. Dois lugares:
 *   1. esta tabela, compilada no plugin;
 *   2. /data/GoldHEN/lunyx_trace.txt, uma linha por metodo:
 *        assembly|namespace|classe|metodo|argc      (argc -1 = qualquer)
 *      O plugin cria o arquivo com comentarios se ele nao existir.
 *
 * Proveniencia: os nomes abaixo foram vistos nos strings do metadata do PS4
 * (informados pelo usuario). Em nenhum deles a classe e conhecida, e nem e
 * certo que sejam metodos (podem ser classe ou evento). Por isso todos estao
 * UNSET e nao sao registrados ate alguem preencher a classe com o que o dump
 * (lunyx_candidates.txt) mostrar. */

#define LUNYX_UNSET NULL

typedef struct {
    const char *assembly;
    const char *namespaze;     /* NULL ou "" = sem namespace */
    const char *class_name;    /* LUNYX_UNSET = nao registrar */
    const char *method;
    int argc;                  /* -1 = qualquer */
} LunyxTraceDefault;

static const LunyxTraceDefault g_trace_defaults[] = {
    { "Assembly-CSharp.dll", NULL, LUNYX_UNSET, "FishCaught", -1 },
    { "Assembly-CSharp.dll", NULL, LUNYX_UNSET, "KeepFish", -1 },
    { "Assembly-CSharp.dll", NULL, LUNYX_UNSET, "GetReward", -1 },
    { "Assembly-CSharp.dll", NULL, LUNYX_UNSET, "ConfirmFishBite", -1 }
};

#define LUNYX_TRACE_DEFAULT_COUNT \
    (sizeof(g_trace_defaults) / sizeof(g_trace_defaults[0]))

/* Limites do logger. Escolha minha, sem base no jogo. */
#define LUNYX_TRACE_LOG_LIMIT 300      /* chamadas gravadas por metodo */
#define LUNYX_TRACE_MAX_PARAMS 12

#endif
