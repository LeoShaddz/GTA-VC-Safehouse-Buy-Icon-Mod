// SafehouseBuyIcon.asi - GTA Vice City PC v1.0
// Mostra o icone de compra (sprite "property") no minimapa e no mapa nas safehouses
// que ainda nao foram compradas, ao mesmo tempo que os demais icones do radar
// (lojas de armas, Pay'n'Spray, etc.). Ao comprar, o jogo cria o icone de salvamento
// no mesmo lugar e o icone de compra some no mesmo instante.
//
// Como funciona (tudo confirmado no gta-vc.exe 1.0 e no main.scm do VC 1.0):
//  - Na inicializacao (novo jogo e ao carregar um save) o script cria um blip sprite 25
//    (property) em cada safehouse e o remove logo em seguida (REMOVE_BLIP).
//    Este plugin intercepta so essa remocao (call em 0x453F5E) e mantem o blip: ele nasce
//    junto com os blips das lojas, criado pelo proprio script.
//  - Quando o script compra/cria o blip de salvamento (sprite 19) nas mesmas coordenadas
//    (calls em 0x457239 / 0x4572FD), o blip de compra e removido na hora.
//  - Lista de blips do jogo: 75 entradas de 0x38 bytes em 0x7D7D38.
//  - Os comandos de blip do VC (ADD_SPRITE_BLIP_FOR_COORD, 0x0570) criam o blip pela funcao
//    0x4C3C00, que chama SetCoordBlip (0x4C3C80) e marca o blip como "curto alcance"
//    (aparece no radar so quando o jogador esta perto, igual as lojas). O plugin usa a mesma.
//  - Ao CARREGAR um save o script nao roda essa parte de novo (os blips vem do proprio save).
//    Nesse caso o gancho no desenho do radar (call em 0x4C45AF) cria o icone de compra
//    ja no primeiro frame em que o radar e desenhado, ou seja, junto com os demais icones.
//  - PlayerMarkerOnTop: o marcador do jogador (radar_centre) e desenhado pelo jogo com o sprite
//    rotativo (0x4C2E70) em 0x4C43E6, ANTES dos blips, dentro de CRadar::DrawBlips (0x4C4200).
//    O plugin adia esse desenho e o refaz logo depois que DrawBlips termina (chamadores em
//    0x49B34C e 0x55AB18), com os mesmos estados de render, deixando o marcador por cima.
//  - Ordem dos icones (DrawUnderMissionIcons=1 no .ini): o icone de compra e desenhado ANTES de todos os outros
//    icones (por baixo dos icones de missao, Ken etc. e tambem dos icones que outros mods desenham na entrada de
//    DrawBlips, como o GTAVCSideMissionIcons). Durante DrawBlips o blip de compra fica com a flag "em uso" = 0 (os
//    lacos do jogo o ignoram) e e desenhado por este plugin com a rotina 0x4C5680 NO SEU DESVIO DO CALL de DrawBlips,
//    ANTES de chamar o DrawBlips (que e onde esses outros mods desenham), tanto no minimapa quanto no mapa grande.
//    Com DrawUnderMissionIcons=0 a ordem e a original do jogo (o blip e desenhado junto com os demais, na ordem da
//    lista de blips).
//  - Com o MenuMapVC.asi, o mapa interativo e desenhado por ele (ver HookMM): o icone de compra sai numa
//    primeira passada, antes dos demais blips.
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>

// ---- Enderecos (VC 1.0) ----
static const DWORD VERSION_ADDR   = 0x601048;
static const DWORD VERSION_VC_1_0 = 0x53FF1B8B;
static const DWORD FN_CLEARBLIP   = 0x4C3990;
static const DWORD FN_SETSPRITE   = 0x4C3780;
static const DWORD FN_DRAWSPRITE  = 0x4C2D00;
static const DWORD CALL_REMOVE    = 0x453F5E;   // call ClearBlip   (REMOVE_BLIP)
static const DWORD CALL_SPRITE_A  = 0x457239;   // call SetBlipSprite
static const DWORD CALL_SPRITE_B  = 0x4572FD;   // call SetBlipSprite
static const DWORD CALL_SPRITE_C  = 0x630459;   // call SetBlipSprite (comando de blip do VC, tipo 5)
static const DWORD CALL_SPRITE_D  = 0x63105B;   // call SetBlipSprite (ADD_SPRITE_BLIP_FOR_COORD 0x0570, tipo 4)
static const DWORD FN_COORDBLIP_SHORT = 0x4C3C00; // wrapper: SetCoordBlip + curto alcance (usado pelo script)
static const DWORD FN_COORDBLIP_LONG  = 0x4C3C80; // SetCoordBlip puro
static const DWORD CALL_RADAR     = 0x4C45AF;   // call DrawRadarSprite
static const DWORD FN_DRAWBLIPS   = 0x4C4200;   // CRadar::DrawBlips (void, cdecl)
static const DWORD CALL_BLIPS_A   = 0x49B34C;   // call DrawBlips (radar/HUD)
static const DWORD CALL_BLIPS_B   = 0x55AB18;   // call DrawBlips (mapa)
static const DWORD FN_RENDERSTATE = 0x649BA0;   // RwRenderStateSet(state, value) cdecl
static const DWORD CALL_CENTRE    = 0x4C43E6;   // call DrawRotatingRadarSprite (marcador do jogador)
static const DWORD FN_DRAWBLIP_COORD = 0x4C5680; // desenha UM blip de coordenada/contato (indice, cdecl) - chamado pelos lacos de DrawBlips
static const DWORD ADDR_MAPMODE   = 0x869665;   // byte: 0 = minimapa, !=0 = mapa grande
static const DWORD ADDR_SKIP1     = 0x7E46F5;   // DrawBlips nao desenha se == 1
static const DWORD ADDR_SKIP2     = 0xA10B45;   // DrawBlips nao desenha se == 0
static const DWORD ADDR_SKIP3     = 0xA10B2A;   // DrawBlips nao desenha se == 2
static const DWORD ADDR_MAPFLAG   = 0xA10B15;   // no mapa grande os blips so sao desenhados se == 0
static const DWORD FN_ROTSPRITE   = 0x4C2E70;   // (sprite*, x, y, angulo, alpha) cdecl
static const DWORD TRACE_BASE     = 0x7D7D38;
static const int   TRACE_COUNT    = 75;
static const int   TRACE_SIZE     = 0x38;
static const int   OFF_TYPE       = 0x04;
static const int   OFF_X          = 0x0C;
static const int   OFF_Y          = 0x10;
static const int   OFF_GEN        = 0x24;
static const int   OFF_INUSE      = 0x27;
static const int   OFF_DISPLAY    = 0x32;       // WORD: < 2 = o MenuMapVC nao desenha o blip
static const int   OFF_SPRITE     = 0x34;
static const int   BLIP_COORD     = 4;
static const int   SPRITE_SAVE    = 19;         // radar_save
static const int   SPRITE_PROPERTY = 25;        // property (icone de compra do script)

typedef int  (__cdecl *SetCoordBlip_t)(int type, float x, float y, float z, int flag, int scale);
typedef void (__cdecl *SetBlipDisplay_t)(int blip, int display);
typedef void (__cdecl *ClearBlip_t)(int blip);
typedef void (__cdecl *SetBlipSprite_t)(int blip, int sprite);
typedef void (__cdecl *Draw_t)(int, int, int, int);
typedef void (__cdecl *DrawBlips_t)(void);
typedef void (__cdecl *RotDraw_t)(int, int, int, int, int);
typedef void (__cdecl *RenderState_t)(int, int);

static SetBlipDisplay_t FnSetBlipDisplay = (SetBlipDisplay_t)0x4C3840;
static ClearBlip_t     OrigClear  = (ClearBlip_t)FN_CLEARBLIP;
static SetBlipSprite_t OrigSprite = (SetBlipSprite_t)FN_SETSPRITE;
static Draw_t          OrigDraw   = NULL;

// ---- Safehouses (coordenadas extraidas do main.scm do VC 1.0) ----
struct Safehouse { const char* key; float x, y, z; bool enabled; int handle; DWORD firstMiss; };
static Safehouse gSH[7] = {
    { "NBMN",  428.4f,   605.9f, 12.2f, true, -1, 0 },
    { "LNKV",  304.5f,   376.3f, 12.7f, true, -1, 0 },
    { "HYCO", -834.8f,  1306.9f, 11.0f, true, -1, 0 },
    { "OCHE",   14.0f, -1500.7f, 12.7f, true, -1, 0 },
    { "WASH",   88.5f,  -804.7f, 11.2f, true, -1, 0 },
    { "VCPT",  531.4f,  1273.7f, 17.6f, true, -1, 0 },
    { "SKUM", -560.1f,   703.6f, 20.5f, true, -1, 0 },
};

static HMODULE hSelf = NULL;
static char    gIni[MAX_PATH];
static bool    gLog = false;
static int     gSprite = SPRITE_PROPERTY;   // sprite mostrado (padrao 25)
static int     gDisplay = 2;                // 2 = so radar/mapa
static int     gDelayMs = 0;                // espera antes de criar o icone (0 = imediato)
static int     gShortRange = 1;             // 1 = curto alcance (igual as lojas do jogo)
static int     gLogged = 0;
static int     gPlayerOnTop = 1;            // 1 = marcador do jogador por cima dos outros icones
static bool    gTopActive = false;          // gancho do marcador do jogador instalado
static int     gUnder = 1;                  // DrawUnderMissionIcons: 1 = icone de compra por baixo dos de missao
static bool    gOrderActive = false;        // icone de compra desenhado por baixo (ganchos de DrawBlips instalados e gUnder=1)
static bool    gDrawnEarly = false;         // o icone de compra ja foi desenhado neste quadro, antes do DrawBlips
static int     gHide[7];                    // indices dos blips de compra ocultados durante DrawBlips
static unsigned char gHideOld[7];
static int     gHideN = 0;
static bool    gInBlips = false;            // dentro de DrawBlips
static bool    gCentreValid = false;
static int     gCentreArgs[5];
static RotDraw_t OrigRot = NULL;
static DrawBlips_t OrigDrawBlips = NULL;

static void Log(const char* fmt, ...)
{
    if (!gLog) return;
    char path[MAX_PATH];
    if (!GetModuleFileNameA(hSelf, path, MAX_PATH)) return;
    char* dot = strrchr(path, '.');
    if (dot) strcpy(dot, ".log"); else strcat(path, ".log");
    FILE* f = fopen(path, "a");
    if (!f) return;
    fprintf(f, "[%lu] ", GetTickCount());
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
    fprintf(f, "\n");
    fclose(f);
}

static inline unsigned char* EntryAt(int i) { return (unsigned char*)(TRACE_BASE + (DWORD)i * TRACE_SIZE); }

// Entrada do blip se o handle ainda for valido (em uso e mesma geracao), senao NULL
static unsigned char* EntryOf(int h)
{
    if (h == -1) return NULL;
    int idx = h & 0xFFFF, gen = (h >> 16) & 0xFFFF;
    if (idx >= TRACE_COUNT) return NULL;
    unsigned char* e = EntryAt(idx);
    if (!e[OFF_INUSE] || *(unsigned short*)(e + OFF_GEN) != gen) return NULL;
    return e;
}

static Safehouse* Match(float x, float y)
{
    for (int i = 0; i < 7; i++)
        if (fabsf(x - gSH[i].x) < 3.0f && fabsf(y - gSH[i].y) < 3.0f) return &gSH[i];
    return NULL;
}

static bool TrackedAlive(const Safehouse& s)
{
    unsigned char* e = EntryOf(s.handle);
    return e && *(int*)(e + OFF_TYPE) == BLIP_COORD && *(unsigned short*)(e + OFF_SPRITE) == gSprite;
}

// ---- Gancho 1: REMOVE_BLIP do script ----
// Primeira remocao de um blip "property" numa safehouse = a do script na inicializacao:
// nao remove, mantem o blip (sera o icone de compra).
static void __cdecl HookRemove(int h)
{
    unsigned char* e = EntryOf(h);
    if (e && gLogged < 40 && *(unsigned short*)(e + OFF_SPRITE) == SPRITE_PROPERTY)
    {
        gLogged++;
        Log("REMOVE_BLIP handle=%08X tipo=%d sprite=%d x=%.1f y=%.1f", h, *(int*)(e + OFF_TYPE),
            *(unsigned short*)(e + OFF_SPRITE), *(float*)(e + OFF_X), *(float*)(e + OFF_Y));
    }
    if (e && *(int*)(e + OFF_TYPE) == BLIP_COORD && *(unsigned short*)(e + OFF_SPRITE) == SPRITE_PROPERTY)
    {
        Safehouse* s = Match(*(float*)(e + OFF_X), *(float*)(e + OFF_Y));
        if (s && s->enabled)
        {
            if (s->handle == h)
            {
                s->handle = -1;                       // o script realmente quer remover (ja estava mantido)
                Log("%s: script removeu o blip mantido", s->key);
            }
            else if (!TrackedAlive(*s))
            {
                s->handle = h;                        // mantem o blip criado pelo script
                if (gSprite != SPRITE_PROPERTY) OrigSprite(h, gSprite);
                Log("%s: blip de compra mantido (handle %08X)", s->key, h);
                return;                               // NAO remove
            }
            // ja existe outro blip de compra nesta safehouse: remove este normalmente (duplicata)
        }
    }
    OrigClear(h);
}

// ---- Gancho 2: SetBlipSprite do script ----
// Sprite 19 (salvamento) criado numa safehouse = foi comprada: remove o icone de compra.
static void __cdecl HookSprite(int blip, int sprite)
{
    OrigSprite(blip, sprite);
    if (sprite != SPRITE_SAVE) return;

    unsigned char* e = EntryOf(blip);
    if (!e) return;
    Safehouse* s = Match(*(float*)(e + OFF_X), *(float*)(e + OFF_Y));
    if (s && s->handle != -1)
    {
        if (TrackedAlive(*s)) OrigClear(s->handle);
        Log("%s comprada: icone de compra removido", s->key);
        s->handle = -1;
    }
}

// ---- Gancho 3: desenho do radar (so limpeza de seguranca) ----
static bool SaveBlipExists(const Safehouse& s)
{
    for (int i = 0; i < TRACE_COUNT; i++)
    {
        unsigned char* e = EntryAt(i);
        if (!e[OFF_INUSE] || *(unsigned short*)(e + OFF_SPRITE) != SPRITE_SAVE) continue;
        if (fabsf(*(float*)(e + OFF_X) - s.x) < 3.0f && fabsf(*(float*)(e + OFF_Y) - s.y) < 3.0f) return true;
    }
    return false;
}

static void Update()
{
    DWORD now = GetTickCount();
    if (now == 0) now = 1;

    for (int i = 0; i < 7; i++)
    {
        Safehouse& s = gSH[i];
        if (!s.enabled) continue;

        if (s.handle != -1 && !TrackedAlive(s)) { s.handle = -1; s.firstMiss = 0; }  // limpo pelo jogo (load/new game)

        if (SaveBlipExists(s))
        {
            // Comprada (ou ja comprada no save): garante que o icone de compra nao exista
            if (s.handle != -1) { OrigClear(s.handle); s.handle = -1; Log("%s: icone de compra removido (salvamento presente)", s.key); }
            s.firstMiss = 0;
            continue;
        }

        if (s.handle != -1) continue;                         // ja temos o icone de compra
        if (s.firstMiss == 0) s.firstMiss = now;
        if ((int)(now - s.firstMiss) < gDelayMs) continue;

        // Mesma chamada que o script usa para ADD_SPRITE_BLIP_FOR_COORD
        SetCoordBlip_t create = (SetCoordBlip_t)(gShortRange ? FN_COORDBLIP_SHORT : FN_COORDBLIP_LONG);
        int h = create(BLIP_COORD, s.x, s.y, s.z, 5, 3);
        if (h == -1) { s.firstMiss = 0; continue; }
        OrigSprite(h, gSprite);
        FnSetBlipDisplay(h, gDisplay);
        s.handle = h;
        Log("%s: icone de compra criado no radar (handle %08X)", s.key, h);
    }
}

// ---- Ordem de desenho: o icone de compra fica POR BAIXO dos demais (icones de missao, Ken etc.) ----
// O DrawBlips desenha os blips em varias passadas; aqui os blips de compra sao ocultados (flag "em uso" = 0) para
// os lacos do jogo nao os desenharem, e sao desenhados por nos ANTES de todos os outros, com a mesma rotina que
// os lacos usam para blips de coordenada (0x4C5680).
static void UnhideBuyBlips()
{
    for (int k = 0; k < gHideN; k++) EntryAt(gHide[k])[OFF_INUSE] = gHideOld[k];
    gHideN = 0;
}

static void HideBuyBlips()
{
    gHideN = 0;
    for (int i = 0; i < 7; i++)
    {
        if (gSH[i].handle == -1 || !TrackedAlive(gSH[i])) continue;
        int idx = gSH[i].handle & 0xFFFF;
        unsigned char* e = EntryAt(idx);
        gHide[gHideN] = idx; gHideOld[gHideN] = e[OFF_INUSE];
        e[OFF_INUSE] = 0;
        gHideN++;
    }
}

static void DrawBuyBlips()
{
    for (int k = 0; k < gHideN; k++) ((void (__cdecl*)(int))FN_DRAWBLIP_COORD)(gHide[k]);
}

// ---- MenuMapVC.asi (mapa interativo) ----
// O MenuMapVC desenha o mapa e depois percorre ele mesmo a lista de blips, em ordem de indice, numa funcao
// (RVA 0x1E630, chamada em RVA 0x1FFE0, thiscall). Para o icone de compra ficar por baixo, a funcao e chamada
// duas vezes: 1a) so com os blips de compra visiveis; 2a) com todos os outros. O MenuMapVC ignora blips com
// "display" < 2, e e isso que se usa para esconder (o flag "em uso" nao e mexido: outros mods usam ele para
// achar posicoes livres da lista). O marcador do jogador, que ele desenha depois do laco, sai nas duas
// chamadas (a segunda cobre a primeira).
static const DWORD MM_RVA_CALL    = 0x0001FFE0;
static const DWORD MM_RVA_FUNC    = 0x0001E630;
static const DWORD MM_RVA_LISTPTR = 0x0005CAE4;
typedef void (__fastcall *MMFn_t)(void* self, void* edxUnused);
static MMFn_t gMMNext = NULL;
static bool   gMMTried = false;
static int    gMMLog = 0;

static void __fastcall HookMM(void* self, void* edxUnused)
{
    bool isBuy[TRACE_COUNT];
    int nBuy = 0;
    memset(isBuy, 0, sizeof(isBuy));
    for (int i = 0; i < 7; i++)
    {
        if (gSH[i].handle == -1 || !TrackedAlive(gSH[i])) continue;
        isBuy[gSH[i].handle & 0xFFFF] = true;
        nBuy++;
    }
    if (!nBuy) { gMMNext(self, edxUnused); return; }

    unsigned short saved[TRACE_COUNT];
    bool hidden[TRACE_COUNT];

    // 1a chamada: so os blips de compra
    for (int i = 0; i < TRACE_COUNT; i++)
    {
        unsigned char* e = EntryAt(i);
        hidden[i] = false;
        if (!isBuy[i] && e[OFF_INUSE]) { saved[i] = *(unsigned short*)(e + OFF_DISPLAY); *(unsigned short*)(e + OFF_DISPLAY) = 0; hidden[i] = true; }
    }
    gMMNext(self, edxUnused);
    for (int i = 0; i < TRACE_COUNT; i++) if (hidden[i]) *(unsigned short*)(EntryAt(i) + OFF_DISPLAY) = saved[i];

    // 2a chamada: tudo, menos os blips de compra
    for (int i = 0; i < TRACE_COUNT; i++)
    {
        unsigned char* e = EntryAt(i);
        hidden[i] = false;
        if (isBuy[i]) { saved[i] = *(unsigned short*)(e + OFF_DISPLAY); *(unsigned short*)(e + OFF_DISPLAY) = 0; hidden[i] = true; }
    }
    gMMNext(self, edxUnused);
    for (int i = 0; i < TRACE_COUNT; i++) if (hidden[i]) *(unsigned short*)(EntryAt(i) + OFF_DISPLAY) = saved[i];

    if (gMMLog < 3) { gMMLog++; Log("MenuMapVC: mapa desenhado em 2 passadas (%d icone(s) de compra por baixo)", nBuy); }
}

// Instalado so depois do primeiro DrawBlips: ai todos os .asi ja carregaram e, se o GTAVCSideMissionIcons tambem
// desviou essa chamada, ele ja o fez - o nosso desvio entra na frente dele (encadeado).
static void InstallMMHook()
{
    HMODULE mm = GetModuleHandleA("MenuMapVC.asi");
    if (!mm) { Log("MenuMapVC.asi nao carregado: mapa do jogo normal."); return; }
    BYTE* base = (BYTE*)mm;
    BYTE* site = base + MM_RVA_CALL;
    BYTE* func = base + MM_RVA_FUNC;
    static const BYTE funcSig[8] = { 0x53, 0x8B, 0xDC, 0x83, 0xEC, 0x08, 0x83, 0xE4 };
    bool ok = false;
    __try
    {
        ok = site[0] == 0xE8 && memcmp(func, funcSig, 8) == 0 && *(DWORD*)(base + MM_RVA_LISTPTR) == TRACE_BASE;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
    if (!ok) { Log("MenuMapVC.asi encontrado, mas e uma versao diferente da esperada: icone de compra nao fica por baixo no mapa dele."); return; }
    DWORD target = (DWORD)(site + 5) + *(int*)(site + 1);
    DWORD old;
    if (!VirtualProtect(site + 1, 4, PAGE_EXECUTE_READWRITE, &old)) { Log("ERRO: VirtualProtect falhou no MenuMapVC"); return; }
    gMMNext = (MMFn_t)target;
    *(int*)(site + 1) = (int)((DWORD)&HookMM - (DWORD)(site + 5));
    VirtualProtect(site + 1, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    Log("MenuMapVC.asi encontrado: mapa interativo desviado (destino anterior %p%s).", (void*)target, (BYTE*)target == func ? "" : ", outro mod ja o desviava - encadeado");
}

static void __cdecl HookRadar(int a, int b, int c, int d)
{
    if (gOrderActive) UnhideBuyBlips();     // Update() precisa enxergar os blips
    Update();               // antes do desenho: o icone ja pode sair neste mesmo frame
    OrigDraw(a, b, c, d);
    if (gOrderActive)
    {
        HideBuyBlips();     // os lacos do jogo nao desenham o blip de compra
        if (!gDrawnEarly) DrawBuyBlips();   // normalmente ja foi desenhado antes do DrawBlips (HookDrawBlips)
    }
}

// Marcador do jogador: adiado para depois dos blips
static void __cdecl HookCentre(int a, int b, int c, int d, int e)
{
    if (gTopActive && gInBlips)
    {
        gCentreArgs[0] = a; gCentreArgs[1] = b; gCentreArgs[2] = c; gCentreArgs[3] = d; gCentreArgs[4] = e;
        gCentreValid = true;
        return;
    }
    OrigRot(a, b, c, d, e);
}

// Substitui as chamadas de CRadar::DrawBlips: desenha tudo e, por ultimo, o marcador do jogador
static void __cdecl HookDrawBlips(void)
{
    gCentreValid = false;
    gInBlips = true;
    gDrawnEarly = false;
    if (gOrderActive)
    {
        const bool bigMap = *(volatile unsigned char*)ADDR_MAPMODE != 0;
        if (!bigMap)
        {
            UnhideBuyBlips();
            Update();                  // minimapa: cria/remove o icone antes de desenhar (o HookRadar so roda dentro do DrawBlips)
        }
        HideBuyBlips();
        // Mesmas condicoes que o inicio do DrawBlips usa para desenhar (no mapa grande, mais a flag do mapa)
        if (*(volatile unsigned char*)ADDR_SKIP1 != 1 && *(volatile unsigned char*)ADDR_SKIP2 != 0 &&
            *(volatile unsigned char*)ADDR_SKIP3 != 2 && (!bigMap || *(volatile unsigned char*)ADDR_MAPFLAG == 0))
        {
            RenderState_t rs0 = (RenderState_t)FN_RENDERSTATE;
            rs0(8, 0); rs0(6, 0); rs0(12, 1); rs0(10, 5); rs0(11, 6); rs0(14, 0);   // mesmos estados que DrawBlips usa
            DrawBuyBlips();            // ANTES do DrawBlips: por baixo dos icones de missao (inclusive os de outros mods)
            gDrawnEarly = true;
        }
    }
    OrigDrawBlips();
    if (gOrderActive) UnhideBuyBlips();
    gInBlips = false;
    if (!gMMTried) { gMMTried = true; if (gOrderActive) InstallMMHook(); }
    if (gCentreValid)
    {
        gCentreValid = false;
        RenderState_t rs = (RenderState_t)FN_RENDERSTATE;
        rs(8, 0); rs(6, 0); rs(12, 1); rs(10, 5); rs(11, 6); rs(14, 0);   // mesmos estados que DrawBlips usa
        OrigRot(gCentreArgs[0], gCentreArgs[1], gCentreArgs[2], gCentreArgs[3], gCentreArgs[4]);
    }
}

// ---- Instalacao ----
static bool PatchCall(DWORD site, DWORD expectedTarget, void* newFn, DWORD* origOut)
{
    if (IsBadReadPtr((void*)site, 5) || *(unsigned char*)site != 0xE8) return false;
    DWORD target = site + 5 + *(int*)(site + 1);
    if (expectedTarget && target != expectedTarget) return false;
    if (origOut) *origOut = target;

    DWORD old;
    if (!VirtualProtect((void*)(site + 1), 4, PAGE_EXECUTE_READWRITE, &old)) return false;
    *(int*)(site + 1) = (int)((DWORD)newFn - (site + 5));
    VirtualProtect((void*)(site + 1), 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void*)site, 5);
    return true;
}

static bool Install()
{
    struct Site { DWORD addr; DWORD expect; void* fn; };
    Site sites[] = {
        { CALL_REMOVE,   FN_CLEARBLIP,  (void*)HookRemove },
        { CALL_SPRITE_A, FN_SETSPRITE,  (void*)HookSprite },
        { CALL_SPRITE_B, FN_SETSPRITE,  (void*)HookSprite },
        { CALL_SPRITE_C, FN_SETSPRITE,  (void*)HookSprite },
        { CALL_SPRITE_D, FN_SETSPRITE,  (void*)HookSprite },
        { CALL_RADAR,    FN_DRAWSPRITE, (void*)HookRadar  },
    };
    const int n = sizeof(sites) / sizeof(sites[0]);

    // Confere todos os pontos antes de alterar qualquer coisa
    for (int i = 0; i < n; i++)
    {
        if (IsBadReadPtr((void*)sites[i].addr, 5) || *(unsigned char*)sites[i].addr != 0xE8) return false;
        if (sites[i].addr + 5 + *(int*)(sites[i].addr + 1) != sites[i].expect) return false;
    }
    DWORD o;
    for (int i = 0; i < n; i++)
        if (!PatchCall(sites[i].addr, sites[i].expect, sites[i].fn, &o)) return false;
    OrigDraw = (Draw_t)FN_DRAWSPRITE;

    // Ganchos de DrawBlips (icone de compra por baixo dos demais) e, opcionalmente, marcador do jogador por cima.
    {
        const DWORD a = CALL_BLIPS_A, b = CALL_BLIPS_B, c = CALL_CENTRE;
        bool okBlips = !IsBadReadPtr((void*)a, 5) && !IsBadReadPtr((void*)b, 5) &&
                       *(unsigned char*)a == 0xE8 && *(unsigned char*)b == 0xE8 &&
                       a + 5 + *(int*)(a + 1) == FN_DRAWBLIPS && b + 5 + *(int*)(b + 1) == FN_DRAWBLIPS;
        bool okCentre = gPlayerOnTop && !IsBadReadPtr((void*)c, 5) && *(unsigned char*)c == 0xE8 &&
                        c + 5 + *(int*)(c + 1) == FN_ROTSPRITE;
        if (okBlips && (gUnder || gPlayerOnTop))
        {
            DWORD t;
            OrigDrawBlips = (DrawBlips_t)FN_DRAWBLIPS;
            OrigRot = (RotDraw_t)FN_ROTSPRITE;
            if (PatchCall(a, FN_DRAWBLIPS, (void*)HookDrawBlips, &t) &&
                PatchCall(b, FN_DRAWBLIPS, (void*)HookDrawBlips, &t))
            {
                gOrderActive = gUnder != 0;
                if (okCentre && PatchCall(c, FN_ROTSPRITE, (void*)HookCentre, &t)) gTopActive = true;
                else if (gPlayerOnTop) Log("PlayerMarkerOnTop: falha ao aplicar o patch");
            }
            else
                Log("DrawBlips: falha ao aplicar o patch - icone de compra na ordem original");
        }
        else if (!okBlips)
            Log("DrawBlips: codigo do jogo diferente do esperado - ordem de desenho original, PlayerMarkerOnTop desativado");
        else
            Log("DrawUnderMissionIcons=0 e PlayerMarkerOnTop=0: ordem de desenho original do jogo.");
    }
    return true;
}

static void Init()
{
    gLog = GetPrivateProfileIntA("Main", "Log", 0, gIni) != 0;
    if (!GetPrivateProfileIntA("Main", "Enable", 1, gIni)) { Log("Desativado no .ini"); return; }

    if (IsBadReadPtr((void*)VERSION_ADDR, 4) || *(DWORD*)VERSION_ADDR != VERSION_VC_1_0)
    { Log("Nao e o GTA VC 1.0 - mod desativado"); return; }

    gSprite  = GetPrivateProfileIntA("Main", "Sprite", SPRITE_PROPERTY, gIni);
    gDisplay = GetPrivateProfileIntA("Main", "Display", 2, gIni);
    gDelayMs = GetPrivateProfileIntA("Main", "DelayMs", 0, gIni);
    gShortRange = GetPrivateProfileIntA("Main", "ShortRange", 1, gIni);
    gPlayerOnTop = GetPrivateProfileIntA("Main", "PlayerMarkerOnTop", 1, gIni) != 0;
    gUnder = GetPrivateProfileIntA("Main", "DrawUnderMissionIcons", 1, gIni) != 0;
    if (gDelayMs < 0) gDelayMs = 0;
    for (int i = 0; i < 7; i++)
    {
        char key[32];
        sprintf(key, "Show_%s", gSH[i].key);
        gSH[i].enabled = GetPrivateProfileIntA("Safehouses", key, 1, gIni) != 0;
    }

    if (!Install()) { Log("Codigo do jogo diferente do esperado - mod desativado"); return; }
    Log("Ativo: sprite=%d display=%d delay=%dms curtoAlcance=%d marcadorNoTopo=%d iconePorBaixo=%d (DrawUnderMissionIcons=%d)", gSprite, gDisplay, gDelayMs, gShortRange, gTopActive ? 1 : 0, gOrderActive ? 1 : 0, gUnder);
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        hSelf = hModule;
        GetModuleFileNameA(hModule, gIni, MAX_PATH);
        char* dot = strrchr(gIni, '.');
        if (dot) strcpy(dot, ".ini"); else strcat(gIni, ".ini");
        Init();   // sincrono: os ganchos precisam estar prontos antes do script do jogo rodar
    }
    return TRUE;
}
