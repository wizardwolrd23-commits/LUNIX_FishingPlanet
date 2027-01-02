#ifndef LUNYX_TRACE_CONFIG_H
#define LUNYX_TRACE_CONFIG_H

/* Lista de metodos que o logger registra. Dois lugares:
 *   1. esta tabela, compilada no plugin;
 *   2. /data/GoldHEN/lunyx_trace.txt, uma linha por metodo:
 *        assembly|namespace|classe|metodo|argc      (argc -1 = qualquer)
 *      O plugin cria o arquivo com comentarios se ele nao existir.
 *
 * Proveniencia: todos os nomes, classes e argc abaixo vem do
 * lunyx_candidates.txt que o usuario gerou no console (dump do proprio
 * jogo). A escolha do que registrar e minha: captura, guardar/soltar, vender
 * e o que aplica recompensa vinda do servidor. Nada aqui foi visto em
 * execucao ainda. */

#define LUNYX_UNSET NULL

typedef struct {
    const char *assembly;
    const char *namespaze;     /* NULL ou "" = sem namespace */
    const char *class_name;    /* LUNYX_UNSET = nao registrar */
    const char *method;
    int argc;                  /* -1 = qualquer */
    const char *sig;           /* NULL ou texto de um tipo de parametro (sobrecarga) */
} LunyxTraceDefault;

static const LunyxTraceDefault g_trace_defaults[] = {
    /* captura */
    { "Assembly-CSharp.dll", NULL, "Game", "ConfirmFishBite", 1 },
    { "Assembly-CSharp.dll", NULL, "Game", "CatchFish", 2 },
    { "Assembly-CSharp.dll", NULL, "GameActionAdapter", "ConfirmFishBite", 0 },
    { "Assembly-CSharp.dll", NULL, "GameFactory.RodSlot", "OnFishCaught", 0 },
    { "Assembly-CSharp.dll", NULL, "CatchedFishInfoHandler", "FishSpawnerFishCaught", 2 },
    /* guardar / soltar */
    { "Assembly-CSharp.dll", NULL, "CatchedFishInfoHandler", "KeepnetOnClick", 0 },
    { "Assembly-CSharp.dll", NULL, "CatchedFishInfoHandler", "ReleaseClick", 0 },
    { "Assembly-CSharp.dll", NULL, "PhotonServerConnection", "ReleaseFishFromFishCage", 1 },
    { "Assembly-CSharp.dll", NULL, "FishcagePanelInit", "OnRelease", 1 },
    /* vender */
    { "Assembly-CSharp.dll", NULL, "ShowDetailedInfo", "SellClick", 0 },
    { "Assembly-CSharp.dll", NULL, "TransferToLocation", "FishSold", 0 },
    { "Assembly-CSharp.dll", NULL, "TournamentHelper", "EndFishSold", 0 },
    /* espera da mordida (nomes de lunyx_bite_names.txt) */
    { "Assembly-CSharp.dll", "FishAI", "Fish1stBehaviour", "Bite", 0 },
    { "Assembly-CSharp.dll", "FishAI", "Fish1stBehaviour", "PredatorSwim", 0 },
    { "Assembly-CSharp.dll", "FishAI", "FishAi", "Bite", 2 },
    { "Assembly-CSharp.dll", "FishAI", "FishAi", "PredatorSwim", 0 },
    { "Assembly-CSharp.dll", NULL, "GameFactory.RodSlot", "OnSendFishBiteConfirmRequest", 1 },
    { "Assembly-CSharp.dll", NULL, "GameFactory.RodSlot", "OnResetFishBiteConfirmRequest", 0 },
    /* caminho de rede: o que o jogo envia e recebe (nomes de
     * lunyx_photon_names.txt). LoadbalancingPeer.SendOperation tem duas
     * sobrecargas com 3 parametros; "sig" escolhe cada uma pelo tipo. */
    { "Assembly-CSharp.dll", "ExitGames.Client.Photon", "LoadbalancingPeer", "SendOperation", 3, "ParameterDictionary" },
    { "Assembly-CSharp.dll", "ExitGames.Client.Photon", "LoadbalancingPeer", "SendOperation", 3, "Dictionary<System.Byte" },
    { "Assembly-CSharp.dll", NULL, "PhotonServerConnection", "Request", 1, NULL },
    { "Assembly-CSharp.dll", NULL, "PhotonServerConnection", "Execute", 1, NULL },
    { "Assembly-CSharp.dll", NULL, "PhotonServerConnection", "SendGameAction", 1, "GameActionType" },
    { "Assembly-CSharp.dll", NULL, "PhotonServerConnection", "SendGameAction", 2, "GameActionCode" },
    { "Assembly-CSharp.dll", NULL, "PhotonServerConnection", "OnOperationResponse", 1, NULL },
    { "Assembly-CSharp.dll", NULL, "PhotonServerConnection", "OnEvent", 1, NULL },
    /* recompensa aplicada a partir da resposta do servidor */
    { "Assembly-CSharp.dll", NULL, "PhotonServerConnection", "ParseMoneyReward", 2 },
    { "Assembly-CSharp.dll", NULL, "PhotonServerConnection", "ParseInventoryExtReward", 2 },
    { "Assembly-CSharp.dll", NULL, "PhotonServerConnection", "HandleMissionReward", 1 },
    { "Assembly-CSharp.dll", NULL, "PhotonServerConnection", "UGCHandleOperationResponse_GetReward", 2 },
    { "FP.ObjectModel.dll", "ObjectModel", "Profile", "GetReward", 1 }
};

/* UNSET de proposito (nao registrados):
 *  - FishCaught: no dump e evento de FishSpawner (campo + add_/remove_), nao
 *    um metodo de captura.
 *  - KeepFish: so aparece como getter de tecla (PlayerActions.get_KeepFish)
 *    e som; nao ha metodo de "guardar" com esse nome. Guardar esta coberto
 *    por KeepnetOnClick acima, que e suposicao minha. */
static const LunyxTraceDefault g_trace_unset[] = {
    { "Assembly-CSharp.dll", NULL, LUNYX_UNSET, "FishCaught", -1 },
    { "Assembly-CSharp.dll", NULL, LUNYX_UNSET, "KeepFish", -1 }
};
#define LUNYX_TRACE_UNSET_COUNT (sizeof(g_trace_unset) / sizeof(g_trace_unset[0]))

#define LUNYX_TRACE_DEFAULT_COUNT \
    (sizeof(g_trace_defaults) / sizeof(g_trace_defaults[0]))

/* 1 = hook no codigo nativo do metodo (pega chamada direta); 0 = so troca do
 * ponteiro no MethodInfo. Um metodo cujo inicio nao da para copiar com
 * seguranca cai sozinho na troca de ponteiro. O arquivo lunyx_trace.txt pode
 * forcar a troca com uma linha "mode=swap". */
#define LUNYX_TRACE_USE_DETOUR 1

/* Limites do logger. Escolha minha, sem base no jogo. */
#define LUNYX_TRACE_LOG_LIMIT 300      /* chamadas gravadas por metodo */
#define LUNYX_TRACE_NET_LOG_LIMIT 1500 /* metodos de rede: mais linhas */
#define LUNYX_TRACE_MAX_PARAMS 12

#endif
