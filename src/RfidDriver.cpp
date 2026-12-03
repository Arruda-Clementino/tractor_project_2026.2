#include <Arduino.h>
#include <string.h>

#include "../lib/RfidDriver.h"
#include "../lib/Pinout.h"

// =====================================================================
// CADASTRO DOS 3 IMPLEMENTOS (substitua pelos UIDs reais das tags)
// =====================================================================
static const char* UID_ROCADEIRA = "E6 FF EF 73";  // Tag 1 = Roçadeira
static const char* UID_ADUBADORA = "F3 6E 79 2D";  // Tag 2 = Adubadora
static const char* UID_REBOQUE   = "XX XX XX XX";  // Tag 3 = Reboque

// Registradores do MFRC522
#define REG_COMMAND   0x01
#define REG_COMIRQ    0x04
#define REG_DIVIRQ    0x05
#define REG_ERROR     0x06
#define REG_FIFODATA  0x09
#define REG_FIFOLEVEL 0x0A
#define REG_BITFRAME  0x0D
#define REG_COLL      0x0E
#define REG_MODE      0x11
#define REG_TXCONTROL 0x14
#define REG_TXASK     0x15
#define REG_CRC_H     0x21
#define REG_CRC_L     0x22
#define REG_RFCFG     0x26   // Ganho de recepção (RxGain)
#define REG_GSN       0x27   // Condutância do driver N da antena
#define REG_CWGSP     0x28   // Condutância do driver P da antena
#define REG_TMODE     0x2A
#define REG_TPRESC    0x2B
#define REG_TRELOAD_H 0x2C
#define REG_TRELOAD_L 0x2D

// Estados da máquina não-bloqueante
enum RfidState : uint8_t {
  ST_IDLE = 0,
  ST_WAIT_REQA,
  ST_WAIT_ANTICOLL,
  ST_WAIT_SELECT_CRC,
  ST_WAIT_SELECT,
  ST_WAIT_HALT_CRC,
  ST_WAIT_HALT
};

static RfidData  data;
static RfidState state        = ST_IDLE;
static uint32_t  stateStartMs = 0;
static byte      uidBuf[5]    = {0};
static char      lastUid[16]  = "";
static uint32_t  lastReadMs   = 0;

// Cooldown para não disparar bip/JSON repetidamente enquanto a tag passa
static const uint32_t SAME_TAG_COOLDOWN_MS = 1200;

// ---------------------------------------------------------------------
// SPI rápido por porta direta no Mega 2560 (mesmos pinos do Pinout.h:
// SS=9 [PH6], SCK=5 [PE3], MOSI=6 [PH3], MISO=7 [PH4], RST=8 [PH5])
// ---------------------------------------------------------------------
#if defined(__AVR_ATmega2560__) && (PIN_RFID_SS == 9) && (PIN_RFID_SCK == 5) && \
    (PIN_RFID_MOSI == 6) && (PIN_RFID_MISO == 7)

static inline void ssLow()  { PORTH &= ~_BV(PH6); }
static inline void ssHigh() { PORTH |=  _BV(PH6); }

static byte spiTransfer(byte out) {
  byte in = 0;
  for (uint8_t i = 0; i < 8; i++) {
    if (out & 0x80) PORTH |=  _BV(PH3);
    else            PORTH &= ~_BV(PH3);
    out <<= 1;

    PORTE |= _BV(PE3);              // SCK HIGH
    in <<= 1;
    if (PINH & _BV(PH4)) in |= 0x01;
    PORTE &= ~_BV(PE3);             // SCK LOW
  }
  return in;
}

#else

static inline void ssLow()  { digitalWrite(PIN_RFID_SS, LOW); }
static inline void ssHigh() { digitalWrite(PIN_RFID_SS, HIGH); }

static byte spiTransfer(byte out) {
  byte in = 0;
  for (uint8_t i = 0; i < 8; i++) {
    digitalWrite(PIN_RFID_MOSI, (out & 0x80) ? HIGH : LOW);
    out <<= 1;
    digitalWrite(PIN_RFID_SCK, HIGH);
    in <<= 1;
    if (digitalRead(PIN_RFID_MISO)) in |= 0x01;
    digitalWrite(PIN_RFID_SCK, LOW);
  }
  return in;
}

#endif

static void writeReg(byte reg, byte value) {
  ssLow();
  spiTransfer((reg << 1) & 0x7E);
  spiTransfer(value);
  ssHigh();
}

static byte readReg(byte reg) {
  ssLow();
  spiTransfer(((reg << 1) & 0x7E) | 0x80);
  byte val = spiTransfer(0x00);
  ssHigh();
  return val;
}

// ---------------------------------------------------------------------
// Comandos assíncronos (iniciam no MFRC522 e retornam imediatamente)
// ---------------------------------------------------------------------
static void startTransceive(const byte* send, byte sendLen, byte validBits) {
  writeReg(REG_COMMAND, 0x00);    // Idle
  writeReg(REG_COMIRQ, 0x7F);     // Limpa interrupções
  writeReg(REG_FIFOLEVEL, 0x80);  // Limpa FIFO
  for (byte i = 0; i < sendLen; i++) {
    writeReg(REG_FIFODATA, send[i]);
  }
  writeReg(REG_BITFRAME, validBits);
  writeReg(REG_COMMAND, 0x0C);               // Transceive
  writeReg(REG_BITFRAME, validBits | 0x80);  // StartSend
  stateStartMs = millis();
}

static void startCalcCRC(const byte* buf, byte len) {
  writeReg(REG_COMMAND, 0x00);    // Idle
  writeReg(REG_DIVIRQ, 0x04);     // Limpa CRCIRq
  writeReg(REG_FIFOLEVEL, 0x80);  // Limpa FIFO
  for (byte i = 0; i < len; i++) {
    writeReg(REG_FIFODATA, buf[i]);
  }
  writeReg(REG_COMMAND, 0x03);    // CalcCRC
  stateStartMs = millis();
}

// Retorna: 0 = em andamento, 1 = concluído com sucesso, -1 = erro/timeout
static int8_t pollTransceive(byte* back, byte* backLen, uint32_t timeoutMs) {
  byte irq = readReg(REG_COMIRQ);
  if (irq & 0x30) {  // RxIRq ou IdleIRq
    writeReg(REG_COMMAND, 0x00);
    if (readReg(REG_ERROR) & 0x1B) return -1;
    if (back && backLen) {
      byte n = readReg(REG_FIFOLEVEL);
      if (n > *backLen) n = *backLen;
      *backLen = n;
      for (byte i = 0; i < n; i++) {
        back[i] = readReg(REG_FIFODATA);
      }
    }
    return 1;
  }
  if ((irq & 0x01) || (millis() - stateStartMs >= timeoutMs)) {
    writeReg(REG_COMMAND, 0x00);
    return -1;
  }
  return 0;
}

static int8_t pollCRC(byte* crcOut, uint32_t timeoutMs) {
  if (readReg(REG_DIVIRQ) & 0x04) {
    writeReg(REG_COMMAND, 0x00);
    crcOut[0] = readReg(REG_CRC_L);
    crcOut[1] = readReg(REG_CRC_H);
    return 1;
  }
  if (millis() - stateStartMs >= timeoutMs) {
    writeReg(REG_COMMAND, 0x00);
    return -1;
  }
  return 0;
}

static void setImplemento(ImplementoTipo tipo, const char* nome, bool ok) {
  data.tipo         = tipo;
  data.identificado = ok;
  strncpy(data.nome, nome, sizeof(data.nome) - 1);
  data.nome[sizeof(data.nome) - 1] = '\0';
}

// ---------------------------------------------------------------------
// Funções públicas
// ---------------------------------------------------------------------
void RfidDriver_Init() {
  pinMode(PIN_RFID_SS,   OUTPUT);
  pinMode(PIN_RFID_SCK,  OUTPUT);
  pinMode(PIN_RFID_MOSI, OUTPUT);
  pinMode(PIN_RFID_MISO, INPUT);
  pinMode(PIN_RFID_RST,  OUTPUT);

  ssHigh();
  digitalWrite(PIN_RFID_SCK, LOW);

  // Reset físico + soft reset
  digitalWrite(PIN_RFID_RST, LOW);
  delay(10);
  digitalWrite(PIN_RFID_RST, HIGH);
  delay(50);
  writeReg(REG_COMMAND, 0x0F);
  delay(50);

  // Timer interno do MFRC522: ~4 ms de timeout (evita travas longas)
  writeReg(REG_TMODE,     0x80);
  writeReg(REG_TPRESC,    0xA9);
  writeReg(REG_TRELOAD_H, 0x00);
  writeReg(REG_TRELOAD_L, 0xA0);

  writeReg(REG_TXASK,     0x40);  // 100% ASK
  writeReg(REG_MODE,      0x3D);  // CRC preset 0x6363

  // --- AJUSTE DE ALCANCE MÁXIMO DA ANTENA ---
  writeReg(REG_RFCFG,     0x70);  // Ganho máximo de recepção: 48 dB (padrão era 33 dB)
  writeReg(REG_GSN,       0xF8);  // Máxima condutância de saída TX
  writeReg(REG_CWGSP,     0x3F);  // Potência máxima contínua da portadora

  // Liga a antena (TX1 e TX2)
  byte tx = readReg(REG_TXCONTROL);
  if ((tx & 0x03) != 0x03) {
    writeReg(REG_TXCONTROL, tx | 0x03);
  }

  setImplemento(IMPLEMENTO_NENHUM, "Nenhum", false);
  strcpy(data.uid, "00 00 00 00");
  state = ST_IDLE;
}

bool RfidDriver_Update() {
  switch (state) {
    case ST_IDLE: {
      byte reqa = 0x26;
      writeReg(REG_COLL, 0x80);
      startTransceive(&reqa, 1, 0x07);
      state = ST_WAIT_REQA;
      return false;
    }

    case ST_WAIT_REQA: {
      byte atqa[2];
      byte atqaLen = sizeof(atqa);
      int8_t res = pollTransceive(atqa, &atqaLen, 5);
      if (res == 0) return false;
      if (res < 0 || atqaLen != 2) {
        state = ST_IDLE;
        return false;
      }
      byte antiCol[2] = {0x93, 0x20};
      startTransceive(antiCol, 2, 0x00);
      state = ST_WAIT_ANTICOLL;
      return false;
    }

    case ST_WAIT_ANTICOLL: {
      byte uidLen = sizeof(uidBuf);
      int8_t res = pollTransceive(uidBuf, &uidLen, 8);
      if (res == 0) return false;
      if (res < 0 || uidLen != 5 ||
          (uidBuf[0] ^ uidBuf[1] ^ uidBuf[2] ^ uidBuf[3]) != uidBuf[4]) {
        state = ST_IDLE;
        return false;
      }
      byte selHdr[7] = {0x93, 0x70, uidBuf[0], uidBuf[1], uidBuf[2], uidBuf[3], uidBuf[4]};
      startCalcCRC(selHdr, 7);
      state = ST_WAIT_SELECT_CRC;
      return false;
    }

    case ST_WAIT_SELECT_CRC: {
      byte crc[2];
      int8_t res = pollCRC(crc, 5);
      if (res == 0) return false;
      if (res < 0) {
        state = ST_IDLE;
        return false;
      }
      byte sel[9] = {
        0x93, 0x70,
        uidBuf[0], uidBuf[1], uidBuf[2], uidBuf[3], uidBuf[4],
        crc[0], crc[1]
      };
      startTransceive(sel, 9, 0x00);
      state = ST_WAIT_SELECT;
      return false;
    }

    case ST_WAIT_SELECT: {
      byte sak[3];
      byte sakLen = sizeof(sak);
      int8_t res = pollTransceive(sak, &sakLen, 8);
      if (res == 0) return false;

      // Inicia Halt da tag para não reler enquanto estiver sobre o leitor
      byte haltCmd[2] = {0x50, 0x00};
      startCalcCRC(haltCmd, 2);
      state = ST_WAIT_HALT_CRC;

      // Formata UID e verifica cooldown para evitar disparos duplicados
      char novoUid[16];
      snprintf(novoUid, sizeof(novoUid), "%02X %02X %02X %02X",
               uidBuf[0], uidBuf[1], uidBuf[2], uidBuf[3]);

      uint32_t now = millis();
      if (strcmp(novoUid, lastUid) == 0 && (now - lastReadMs < SAME_TAG_COOLDOWN_MS)) {
        lastReadMs = now;
        return false;
      }

      strcpy(lastUid, novoUid);
      lastReadMs = now;
      strcpy(data.uid, novoUid);

      if      (strcmp(data.uid, UID_ROCADEIRA) == 0) setImplemento(IMPLEMENTO_1, "Rocadeira", true);
      else if (strcmp(data.uid, UID_ADUBADORA) == 0) setImplemento(IMPLEMENTO_2, "Adubadora", true);
      else if (strcmp(data.uid, UID_REBOQUE)   == 0) setImplemento(IMPLEMENTO_3, "Reboque",   true);
      else                                           setImplemento(IMPLEMENTO_DESCONHECIDO, "Desconhecido", false);

      return true;
    }

    case ST_WAIT_HALT_CRC: {
      byte crc[2];
      int8_t res = pollCRC(crc, 5);
      if (res == 0) return false;
      if (res < 0) {
        state = ST_IDLE;
        return false;
      }
      byte haltPacket[4] = {0x50, 0x00, crc[0], crc[1]};
      startTransceive(haltPacket, 4, 0x00);
      state = ST_WAIT_HALT;
      return false;
    }

    case ST_WAIT_HALT: {
      int8_t res = pollTransceive(nullptr, nullptr, 5);
      if (res == 0) return false;
      state = ST_IDLE;
      return false;
    }
  }

  state = ST_IDLE;
  return false;
}

RfidData RfidDriver_Get() {
  return data;
}