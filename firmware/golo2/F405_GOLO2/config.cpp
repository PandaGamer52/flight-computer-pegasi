#include "config.h"
#include "flashrec.h"

// ── Valores de LAZARUS ──
#ifdef BENCH_TEST
  float    LIFTOFF_THRESH    = 12.0f;
  float    MAIN_ALTITUDE_M   = 3.0f;
  float    VEL_TOUCHDOWN     = 1.0f;
  uint32_t MIN_THRUST_APOGEE = 200;
#else
  float    LIFTOFF_THRESH    = 35.0f;
  float    MAIN_ALTITUDE_M   = 450.0f;
  float    VEL_TOUCHDOWN     = 3.0f;
  uint32_t MIN_THRUST_APOGEE = 1500;
#endif

float    ALLOWED_ACC_ERR  = 0.6f;
float    ALLOWED_GYRO_ERR = 10.0f;
uint16_t THRESH_CALIB     = 1000;
uint16_t THRESH_LIFTOFF   = 10;
uint16_t THRESH_COASTING  = 10;
uint16_t THRESH_APOGEE    = 30;
uint16_t THRESH_MAIN      = 30;
uint16_t THRESH_TOUCHDOWN = 100;
uint16_t MOTION_ALERT_MIN = 50;

float NOISE_IMU       = 0.004f;
float NOISE_BARO      = 900.0f;
float NOISE_BARO_INIT = 9.0f;
float NOISE_OFFSET    = 0.000001f;

// Offsets de la placa de LAZARUS: recalibrar Golo 2 desde Testeo
float AX_OFF =  -0.09909f;
float AY_OFF =   0.15323f;
float AZ_OFF =   0.00000f;
float GX_OFF =   0.00087f;
float GY_OFF =   0.00666f;
float GZ_OFF =   0.00529f;

float twoKp = 2.0f * 0.5f;
float twoKi = 2.0f * 0.01f;

uint32_t PYRO_EN_LEAD_MS  = 500;
uint32_t PYRO_PULSE_MS    = 500;
bool     PYRO_CONT_ENABLE = true;
float    CONT_THRESHOLD_V = 0.3f;

uint8_t  BAT_CELLS      = 3;
float    SHUNT_OHM      = 0.010f;    // cambiar por el valor real de R39
float    BAT_ALERT_CELL = 3.5f;

float    LORA_MHZ   = 916.0f;
float    LORA_BW    = 250.0f;
uint8_t  LORA_SF    = 7;
uint8_t  LORA_CR    = 5;
int8_t   LORA_POWER = 22;
uint16_t LORA_TX_MS = 25;

char MISSION[16] = "GOLO 2";

// ── Tabla para el modo USB: nombre = el de la variable ──
#define CF(v, t, lo, hi)   { #v, (void *)&v, t, lo, hi, false }
#define CFM(v, t, lo, hi)  { #v, (void *)&v, t, lo, hi, true }    // cambia con BENCH_TEST
const CfgField CFG_FIELDS[] = {
  CFM(LIFTOFF_THRESH,    T_F32, 5, 200),
  CFM(MAIN_ALTITUDE_M,   T_F32, 0, 5000),
  CFM(VEL_TOUCHDOWN,     T_F32, 0.1f, 20),
  CFM(MIN_THRUST_APOGEE, T_U32, 0, 30000),
  CF(ALLOWED_ACC_ERR,    T_F32, 0.05f, 5),
  CF(ALLOWED_GYRO_ERR,   T_F32, 0.1f, 100),
  CF(THRESH_CALIB,       T_U16, 10, 60000),
  CF(THRESH_LIFTOFF,     T_U16, 1, 1000),
  CF(THRESH_COASTING,    T_U16, 1, 1000),
  CF(THRESH_APOGEE,      T_U16, 1, 1000),
  CF(THRESH_MAIN,        T_U16, 1, 1000),
  CF(THRESH_TOUCHDOWN,   T_U16, 1, 10000),
  CF(MOTION_ALERT_MIN,   T_U16, 0, 10000),
  CF(NOISE_IMU,          T_F32, 0, 100),
  CF(NOISE_BARO,         T_F32, 0, 100000),
  CF(NOISE_BARO_INIT,    T_F32, 0, 100000),
  CF(NOISE_OFFSET,       T_F32, 0, 1),
  CF(AX_OFF,             T_F32, -5, 5),
  CF(AY_OFF,             T_F32, -5, 5),
  CF(AZ_OFF,             T_F32, -5, 5),
  CF(GX_OFF,             T_F32, -1, 1),
  CF(GY_OFF,             T_F32, -1, 1),
  CF(GZ_OFF,             T_F32, -1, 1),
  CF(twoKp,              T_F32, 0, 40),
  CF(twoKi,              T_F32, 0, 10),
  CF(PYRO_EN_LEAD_MS,    T_U32, 50, 5000),
  CF(PYRO_PULSE_MS,      T_U32, 50, 5000),
  CF(PYRO_CONT_ENABLE,   T_BOOL, 0, 1),
  CF(CONT_THRESHOLD_V,   T_F32, 0.05f, 3.0f),
  CF(BAT_CELLS,          T_U8,  1, 6),
  CF(SHUNT_OHM,          T_F32, 0.0005f, 1),
  CF(BAT_ALERT_CELL,     T_F32, 3.0f, 4.2f),
  CF(LORA_MHZ,           T_F32, 902, 928),
  CF(LORA_BW,            T_F32, 7.8f, 500),
  CF(LORA_SF,            T_U8,  5, 12),
  CF(LORA_CR,            T_U8,  5, 8),
  CF(LORA_POWER,         T_I8,  -9, 22),
  CF(LORA_TX_MS,         T_U16, 20, 5000),
};
#undef CF
#undef CFM
const uint8_t CFG_FIELD_COUNT = sizeof(CFG_FIELDS) / sizeof(CFG_FIELDS[0]);

float config_get(const CfgField &f) {
  switch (f.type) {
    case T_F32:  return *(float *)f.ptr;
    case T_U32:  return (float)*(uint32_t *)f.ptr;
    case T_U16:  return *(uint16_t *)f.ptr;
    case T_U8:   return *(uint8_t *)f.ptr;
    case T_I8:   return *(int8_t *)f.ptr;
    default:     return *(bool *)f.ptr ? 1.0f : 0.0f;
  }
}

static void put(const CfgField &f, float v) {
  switch (f.type) {
    case T_F32:  *(float *)f.ptr    = v; break;
    case T_U32:  *(uint32_t *)f.ptr = (uint32_t)lroundf(v); break;
    case T_U16:  *(uint16_t *)f.ptr = (uint16_t)lroundf(v); break;
    case T_U8:   *(uint8_t *)f.ptr  = (uint8_t)lroundf(v); break;
    case T_I8:   *(int8_t *)f.ptr   = (int8_t)lroundf(v); break;
    default:     *(bool *)f.ptr     = v >= 0.5f; break;
  }
}

bool config_set(const char *name, float v) {
  for (uint8_t i = 0; i < CFG_FIELD_COUNT; i++) {
    if (strcmp(CFG_FIELDS[i].name, name)) continue;
    if (isnan(v) || v < CFG_FIELDS[i].lo || v > CFG_FIELDS[i].hi) return false;
    put(CFG_FIELDS[i], v);
    return true;
  }
  return false;
}

// ── Guardado: dos copias (A/B) con número de secuencia y CRC32 ──
// Cada valor se guarda con el hash de su nombre, así agregar o quitar
// parámetros en otra versión no revuelve los demás.
static constexpr uint32_t CFG_MAGIC = 0x4F4C4F47UL;   // "GOLO"
static constexpr uint32_t ADDR[2]   = {0x010000UL, 0x011000UL};   // fuera de los registros (0x0000-0x3FFF)

struct __attribute__((packed)) CfgEntry { uint32_t h; float v; };
struct __attribute__((packed)) CfgBlob {
  uint32_t magic;
  uint32_t seq;
  uint8_t  bench;          // con qué BENCH_TEST se guardó
  uint8_t  n;
  uint16_t pad;
  CfgEntry e[64];
  char     mission[16];
  uint32_t crc;
};

static uint32_t seq = 0;
static bool fromFlash = false;
static float defaults[64];
static char  defMission[16];
static bool  defaultsSaved = false;

static uint32_t crc32(const void *data, size_t len) {
  const uint8_t *p = (const uint8_t *)data;
  uint32_t crc = 0xFFFFFFFFUL;
  while (len--) {
    crc ^= *p++;
    for (uint8_t i = 0; i < 8; i++) crc = (crc >> 1) ^ (0xEDB88320UL & (-(int32_t)(crc & 1)));
  }
  return ~crc;
}

static uint32_t hashName(const char *s) {     // FNV-1a
  uint32_t h = 2166136261UL;
  while (*s) { h ^= (uint8_t)*s++; h *= 16777619UL; }
  return h;
}

#ifdef BENCH_TEST
static constexpr uint8_t BENCH = 1;
#else
static constexpr uint8_t BENCH = 0;
#endif

static void saveDefaults() {
  if (defaultsSaved) return;
  for (uint8_t i = 0; i < CFG_FIELD_COUNT; i++) defaults[i] = config_get(CFG_FIELDS[i]);
  memcpy(defMission, MISSION, sizeof(defMission));
  defaultsSaved = true;
}

void config_defaults() {
  saveDefaults();
  for (uint8_t i = 0; i < CFG_FIELD_COUNT; i++) put(CFG_FIELDS[i], defaults[i]);
  memcpy(MISSION, defMission, sizeof(MISSION));
}

static bool readBlob(uint8_t k, CfgBlob &b) {
  if (!flash_raw_read(ADDR[k], (uint8_t *)&b, sizeof(b))) return false;
  return b.magic == CFG_MAGIC && b.n <= 64 && b.crc == crc32(&b, sizeof(b) - 4);
}

bool config_load() {
  saveDefaults();
  CfgBlob a, b;
  bool okA = readBlob(0, a), okB = readBlob(1, b);
  if (!okA && !okB) return false;
  CfgBlob &u = (okA && (!okB || a.seq >= b.seq)) ? a : b;
  for (uint8_t i = 0; i < CFG_FIELD_COUNT; i++) {
    // los umbrales de BENCH_TEST no se mezclan con los de vuelo real
    if (CFG_FIELDS[i].modeDep && u.bench != BENCH) continue;
    uint32_t h = hashName(CFG_FIELDS[i].name);
    for (uint8_t j = 0; j < u.n; j++)
      if (u.e[j].h == h) { put(CFG_FIELDS[i], u.e[j].v); break; }
  }
  memcpy(MISSION, u.mission, sizeof(MISSION));
  MISSION[sizeof(MISSION) - 1] = 0;
  seq = u.seq;
  fromFlash = true;
  return true;
}

bool config_save() {
  static CfgBlob b;
  memset(&b, 0xFF, sizeof(b));
  b.magic = CFG_MAGIC;
  b.seq   = seq + 1;
  b.bench = BENCH;
  b.n     = CFG_FIELD_COUNT;
  b.pad   = 0;
  for (uint8_t i = 0; i < CFG_FIELD_COUNT; i++) { b.e[i].h = hashName(CFG_FIELDS[i].name); b.e[i].v = config_get(CFG_FIELDS[i]); }
  memcpy(b.mission, MISSION, sizeof(b.mission));
  b.crc = crc32(&b, sizeof(b) - 4);
  uint8_t k = b.seq & 1;                     // alterna A/B: si se corta la luz queda la otra
  if (!flash_raw_erase4k(ADDR[k]) || !flash_raw_write(ADDR[k], (uint8_t *)&b, sizeof(b))) return false;
  CfgBlob chk;
  if (!readBlob(k, chk) || chk.seq != b.seq) return false;
  seq = b.seq;
  fromFlash = true;
  return true;
}

bool     config_from_flash() { return fromFlash; }
uint32_t config_seq()        { return seq; }
