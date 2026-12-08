#include <ESP32Servo.h>

// Instâncias dos Servos
Servo pescoco;
Servo coxaEsquerda;
Servo peEsquerdo;
Servo coxaDireita;
Servo peDireito;

// Pinos dos Servos no ESP32-S3 (evitando pinos de strapping/flash/PSRAM)
const int PINO_SERVO_PESCOCO   = 4;
const int PINO_SERVO_COXA_ESQ  = 5;
const int PINO_SERVO_PE_ESQ    = 16;
const int PINO_SERVO_COXA_DIR  = 17;
const int PINO_SERVO_PE_DIR    = 18;

// Pinos do Sensor Ultrassônico (HC-SR04: usar divisor de tensão em ECHO para 3.3V)
const int pinoTrig = 14;
const int pinoEcho = 12;

// Pinos reservados para Microfone Digital I2S (ex.: INMP441 / SPH0645) sem conflito
const int PINO_MIC_I2S_SCK = 41; // Bit Clock (BCLK)
const int PINO_MIC_I2S_WS  = 42; // Word Select (LRCLK)
const int PINO_MIC_I2S_SD  = 2;  // Serial Data (DOUT do microfone)

// Posições Neutras / Seguras
const int POS_NEUTRA_PESCOCO  = 90;
const int POS_NEUTRA_PE_ESQ   = 90;
const int POS_NEUTRA_PE_DIR   = 90;
const int POS_NEUTRA_COXA_ESQ = 90;
const int POS_NEUTRA_COXA_DIR = 90;

// Ângulo de movimentação das pernas e cabeça
const int anguloPescoco = 40;
const int anguloPernas = 20;

// Variáveis de controle de posição atual dos servos
int posAtualPescoco  = POS_NEUTRA_PESCOCO;
int posAtualPeEsq    = POS_NEUTRA_PE_ESQ;
int posAtualPeDir    = POS_NEUTRA_PE_DIR;
int posAtualCoxaEsq  = POS_NEUTRA_COXA_ESQ;
int posAtualCoxaDir  = POS_NEUTRA_COXA_DIR;

// Variável global de controle de direção (1 = Frente)
int caminhoLivre = 1;

// Distância mínima de um obstáculo em centímetros
int distanciaObstaculo = 20;

bool andarPasso(int peEsqAlvo, int peDirAlvo, int coxaEsqAlvo, int coxaDirAlvo, bool checarObstaculo = true);
float lerDistancia();
void irParaPosicaoInicial();
bool moverPescoco(int alvo);

void setup() {
  Serial.begin(115200);

  // Configura pinos do sensor ultrassônico e reserva pinos do microfone I2S
  pinMode(pinoTrig, OUTPUT);
  pinMode(pinoEcho, INPUT);
  pinMode(PINO_MIC_I2S_SCK, INPUT);
  pinMode(PINO_MIC_I2S_WS, INPUT);
  pinMode(PINO_MIC_I2S_SD, INPUT);

  // Aloca timers PWM para os servos no ESP32-S3
  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);

  pescoco.setPeriodHertz(50);
  coxaEsquerda.setPeriodHertz(50);
  peEsquerdo.setPeriodHertz(50);
  coxaDireita.setPeriodHertz(50);
  peDireito.setPeriodHertz(50);

  pescoco.attach(PINO_SERVO_PESCOCO, 500, 2400);
  coxaEsquerda.attach(PINO_SERVO_COXA_ESQ, 500, 2400);
  peEsquerdo.attach(PINO_SERVO_PE_ESQ, 500, 2400);
  coxaDireita.attach(PINO_SERVO_COXA_DIR, 500, 2400);
  peDireito.attach(PINO_SERVO_PE_DIR, 500, 2400);

  // Força o envio imediato para a posição neutra ao ligar
  pescoco.write(POS_NEUTRA_PESCOCO);
  peEsquerdo.write(POS_NEUTRA_PE_ESQ);
  peDireito.write(POS_NEUTRA_PE_DIR);
  coxaEsquerda.write(POS_NEUTRA_COXA_ESQ);
  coxaDireita.write(POS_NEUTRA_COXA_DIR);
}

void loop() {

  if (caminhoLivre == 1) {

    float distancia = lerDistancia();
    float distanciaEsq = 0;
    float distanciaDir = 0;

    Serial.print("Distancia: ");
    Serial.print(distancia);
    Serial.println(" cm");

    if (distancia <= distanciaObstaculo && distancia > 0) {
      Serial.println("Obstáculo próximo! Parando e voltando à posição segura...");
      irParaPosicaoInicial();

      moverPescoco(POS_NEUTRA_PESCOCO+anguloPescoco);
      distanciaEsq = lerDistancia();
      Serial.print("Distância Esquerda: ");
      Serial.println(distanciaEsq);

      moverPescoco(POS_NEUTRA_PESCOCO-anguloPescoco);
      distanciaDir = lerDistancia();
      Serial.print("Distância Direita: ");
      Serial.println(distanciaDir);

      if (distancia <= distanciaObstaculo && distanciaEsq <= distanciaObstaculo && distanciaDir <= distanciaObstaculo) {
        Serial.println("Decisão: Beco sem saída! Executando manobra de escape...");
        caminhoLivre = 7;
      }
      else if (distanciaDir > distanciaEsq) {
        caminhoLivre = 2;
        Serial.println("Decisão: Virar à Direita");
      }
      else {
        caminhoLivre = 4;
        Serial.println("Decisão: Virar à Esquerda");
      }

      irParaPosicaoInicial();
      delay(500); // Pausa de segurança
    }
  }

  switch (caminhoLivre) {
    case 1:
      // Andar para FRENTE
      //       PéEsq | PéDir | CoxaEsq | CoxaDir
      if (!andarPasso(POS_NEUTRA_PE_ESQ-anguloPernas,  POS_NEUTRA_PE_DIR-anguloPernas, POS_NEUTRA_COXA_ESQ+anguloPernas, POS_NEUTRA_COXA_DIR+anguloPernas, true)) return;
      if (!andarPasso(POS_NEUTRA_PE_ESQ+anguloPernas,  POS_NEUTRA_PE_DIR+anguloPernas, POS_NEUTRA_COXA_ESQ-anguloPernas,  POS_NEUTRA_COXA_DIR-anguloPernas, true)) return;
      break;

    case 2:
      // Andar para TRÁS
      //       PéEsq | PéDir | CoxaEsq | CoxaDir
      andarPasso(POS_NEUTRA_PE_ESQ+anguloPernas,  POS_NEUTRA_PE_DIR+anguloPernas, POS_NEUTRA_COXA_ESQ+anguloPernas, POS_NEUTRA_COXA_DIR+anguloPernas, false);
      andarPasso(POS_NEUTRA_PE_ESQ-anguloPernas,  POS_NEUTRA_PE_DIR-anguloPernas, POS_NEUTRA_COXA_ESQ-anguloPernas,  POS_NEUTRA_COXA_DIR-anguloPernas, false);

      // Virar para DIREITA (Giro curto / Próprio eixo)
      //       PéEsq | PéDir | CoxaEsq | CoxaDir
      andarPasso(POS_NEUTRA_PE_ESQ-anguloPernas,  POS_NEUTRA_PE_DIR-anguloPernas, POS_NEUTRA_COXA_ESQ-anguloPernas,  POS_NEUTRA_COXA_DIR+anguloPernas, false);
      andarPasso(POS_NEUTRA_PE_ESQ+anguloPernas,  POS_NEUTRA_PE_DIR+anguloPernas, POS_NEUTRA_COXA_ESQ+anguloPernas, POS_NEUTRA_COXA_DIR-anguloPernas, false);

      andarPasso(POS_NEUTRA_PE_ESQ-anguloPernas,  POS_NEUTRA_PE_DIR-anguloPernas, POS_NEUTRA_COXA_ESQ-anguloPernas,  POS_NEUTRA_COXA_DIR+anguloPernas, false);
      andarPasso(POS_NEUTRA_PE_ESQ+anguloPernas,  POS_NEUTRA_PE_DIR+anguloPernas, POS_NEUTRA_COXA_ESQ+anguloPernas, POS_NEUTRA_COXA_DIR-anguloPernas, false);
      caminhoLivre = 1;
      break;

    case 3:
      // Virar para DIREITA (Giro longo)
      //       PéEsq | PéDir | CoxaEsq | CoxaDir
      andarPasso(POS_NEUTRA_PE_ESQ-anguloPernas,  POS_NEUTRA_PE_DIR-anguloPernas, POS_NEUTRA_COXA_ESQ, POS_NEUTRA_COXA_DIR+anguloPernas, false);
      andarPasso(POS_NEUTRA_PE_ESQ+anguloPernas,  POS_NEUTRA_PE_DIR+anguloPernas, POS_NEUTRA_COXA_ESQ-anguloPernas, POS_NEUTRA_COXA_DIR-anguloPernas, false);
      caminhoLivre = 1;
      break;

    case 4:
      // Andar para TRÁS
      //       PéEsq | PéDir | CoxaEsq | CoxaDir
      andarPasso(POS_NEUTRA_PE_ESQ+anguloPernas,  POS_NEUTRA_PE_DIR+anguloPernas, POS_NEUTRA_COXA_ESQ+anguloPernas, POS_NEUTRA_COXA_DIR+anguloPernas, false);
      andarPasso(POS_NEUTRA_PE_ESQ-anguloPernas,  POS_NEUTRA_PE_DIR-anguloPernas, POS_NEUTRA_COXA_ESQ-anguloPernas,  POS_NEUTRA_COXA_DIR-anguloPernas, false);

      // Virar para ESQUERDA (Giro curto / Próprio eixo)
      //       PéEsq | PéDir | CoxaEsq | CoxaDir
      andarPasso(POS_NEUTRA_PE_ESQ-anguloPernas,  POS_NEUTRA_PE_DIR-anguloPernas, POS_NEUTRA_COXA_ESQ+anguloPernas, POS_NEUTRA_COXA_DIR-anguloPernas, false);
      andarPasso(POS_NEUTRA_PE_ESQ+anguloPernas, POS_NEUTRA_PE_DIR+anguloPernas, POS_NEUTRA_COXA_ESQ-anguloPernas,  POS_NEUTRA_COXA_DIR+anguloPernas, false);

      andarPasso(POS_NEUTRA_PE_ESQ-anguloPernas,  POS_NEUTRA_PE_DIR-anguloPernas, POS_NEUTRA_COXA_ESQ+anguloPernas, POS_NEUTRA_COXA_DIR-anguloPernas, false);
      andarPasso(POS_NEUTRA_PE_ESQ+anguloPernas,  POS_NEUTRA_PE_DIR+anguloPernas, POS_NEUTRA_COXA_ESQ-anguloPernas,  POS_NEUTRA_COXA_DIR+anguloPernas, false);
      caminhoLivre = 1;
      break;

    case 5:
      // Virar para ESQUERDA (Giro longo)
      //       PéEsq | PéDir | CoxaEsq | CoxaDir
      andarPasso(POS_NEUTRA_PE_ESQ-anguloPernas,  POS_NEUTRA_PE_DIR-anguloPernas, POS_NEUTRA_COXA_ESQ+anguloPernas, POS_NEUTRA_COXA_DIR+anguloPernas, false);
      andarPasso(POS_NEUTRA_PE_ESQ+anguloPernas,  POS_NEUTRA_PE_DIR+anguloPernas, POS_NEUTRA_COXA_ESQ-anguloPernas,  POS_NEUTRA_COXA_DIR, false);
      caminhoLivre = 1;
      break;

    case 6:
      // Andar para TRÁS
      //       PéEsq | PéDir | CoxaEsq | CoxaDir
      andarPasso(POS_NEUTRA_PE_ESQ+anguloPernas,  POS_NEUTRA_PE_DIR+anguloPernas, POS_NEUTRA_COXA_ESQ+anguloPernas, POS_NEUTRA_COXA_DIR+anguloPernas, false);
      andarPasso(POS_NEUTRA_PE_ESQ-anguloPernas,  POS_NEUTRA_PE_DIR-anguloPernas, POS_NEUTRA_COXA_ESQ-anguloPernas,  POS_NEUTRA_COXA_DIR-anguloPernas, false);
      caminhoLivre = 1;
      break;

    case 7:
      // Andar para TRÁS
      //       PéEsq | PéDir | CoxaEsq | CoxaDir
      andarPasso(POS_NEUTRA_PE_ESQ+anguloPernas,  POS_NEUTRA_PE_DIR+anguloPernas, POS_NEUTRA_COXA_ESQ+anguloPernas, POS_NEUTRA_COXA_DIR+anguloPernas, false);
      andarPasso(POS_NEUTRA_PE_ESQ-anguloPernas,  POS_NEUTRA_PE_DIR-anguloPernas, POS_NEUTRA_COXA_ESQ-anguloPernas,  POS_NEUTRA_COXA_DIR-anguloPernas, false);

      andarPasso(POS_NEUTRA_PE_ESQ+anguloPernas,  POS_NEUTRA_PE_DIR+anguloPernas, POS_NEUTRA_COXA_ESQ+anguloPernas, POS_NEUTRA_COXA_DIR+anguloPernas, false);
      andarPasso(POS_NEUTRA_PE_ESQ-anguloPernas,  POS_NEUTRA_PE_DIR-anguloPernas, POS_NEUTRA_COXA_ESQ-anguloPernas,  POS_NEUTRA_COXA_DIR-anguloPernas, false);

      // Virar para ESQUERDA (Giro curto / Próprio eixo)
      //       PéEsq | PéDir | CoxaEsq | CoxaDir
      andarPasso(POS_NEUTRA_PE_ESQ-anguloPernas,  POS_NEUTRA_PE_DIR-anguloPernas, POS_NEUTRA_COXA_ESQ+anguloPernas, POS_NEUTRA_COXA_DIR-anguloPernas, false);
      andarPasso(POS_NEUTRA_PE_ESQ+anguloPernas,  POS_NEUTRA_PE_DIR+anguloPernas, POS_NEUTRA_COXA_ESQ-anguloPernas,  POS_NEUTRA_COXA_DIR+anguloPernas, false);

      andarPasso(POS_NEUTRA_PE_ESQ-anguloPernas,  POS_NEUTRA_PE_DIR-anguloPernas, POS_NEUTRA_COXA_ESQ+anguloPernas, POS_NEUTRA_COXA_DIR-anguloPernas, false);
      andarPasso(POS_NEUTRA_PE_ESQ+anguloPernas,  POS_NEUTRA_PE_DIR+anguloPernas, POS_NEUTRA_COXA_ESQ-anguloPernas,  POS_NEUTRA_COXA_DIR+anguloPernas, false);
      caminhoLivre = 1;
      break;

  }

}

// -------------------------------------------------------------
// FUNÇÕES AUXILIARES DE NAVEGAÇÃO E SENSORES
// -------------------------------------------------------------

// Lê a distância em cm do sensor ultrassônico
float lerDistancia() {
  digitalWrite(pinoTrig, LOW);
  delayMicroseconds(2);
  digitalWrite(pinoTrig, HIGH);
  delayMicroseconds(10);
  digitalWrite(pinoTrig, LOW);

  long duracao = pulseIn(pinoEcho, HIGH, 20000);
  if (duracao == 0) return 999.0;

  return (duracao * 0.034) / 2.0;
}

// Move todos os servos suavemente de onde estão até a posição neutra
void irParaPosicaoInicial() {
  int maxPassos1 = max((int)abs(POS_NEUTRA_PE_ESQ - posAtualPeEsq), (int)abs(POS_NEUTRA_PE_DIR - posAtualPeDir));
  int maxPassos2 = max((int)abs(POS_NEUTRA_COXA_ESQ - posAtualCoxaEsq), (int)abs(POS_NEUTRA_COXA_DIR - posAtualCoxaDir));
  int maxPassos3 = max(maxPassos1, maxPassos2);
  int maxPassos  = max(maxPassos3, (int)abs(POS_NEUTRA_PESCOCO - posAtualPescoco)); // Inclui o pescoço no cálculo

  if (maxPassos > 0) {
    int peEsqIni   = posAtualPeEsq,   peDirIni   = posAtualPeDir;
    int coxaEsqIni = posAtualCoxaEsq, coxaDirIni = posAtualCoxaDir;
    int pescocoIni = posAtualPescoco;

    for (int i = 0; i <= maxPassos; i++) {
      posAtualPeEsq   = map(i, 0, maxPassos, peEsqIni,   POS_NEUTRA_PE_ESQ);
      posAtualPeDir   = map(i, 0, maxPassos, peDirIni,   POS_NEUTRA_PE_DIR);
      posAtualCoxaEsq = map(i, 0, maxPassos, coxaEsqIni, POS_NEUTRA_COXA_ESQ);
      posAtualCoxaDir = map(i, 0, maxPassos, coxaDirIni, POS_NEUTRA_COXA_DIR);
      posAtualPescoco = map(i, 0, maxPassos, pescocoIni, POS_NEUTRA_PESCOCO); // Atualiza o pescoço

      peEsquerdo.write(posAtualPeEsq);
      peDireito.write(posAtualPeDir);
      coxaEsquerda.write(posAtualCoxaEsq);
      coxaDireita.write(posAtualCoxaDir);
      pescoco.write(posAtualPescoco); // Envia o comando para o servo do pescoço

      delay(10);
    }
  }
}

// Executa um passo partindo da posição ATUAL até a posição ALVO de forma fluida
bool andarPasso(int peEsqAlvo, int peDirAlvo, int coxaEsqAlvo, int coxaDirAlvo, bool checarObstaculo) {

  // --- FASE 1: Movimento dos Pés ---
  int maxPassosPes = max((int)abs(peEsqAlvo - posAtualPeEsq), (int)abs(peDirAlvo - posAtualPeDir));

  if (maxPassosPes > 0) {
    int peEsqIni = posAtualPeEsq;
    int peDirIni = posAtualPeDir;

    for (int i = 0; i <= maxPassosPes; i++) {
      if (checarObstaculo && (i % 5 == 0)) {
        float d = lerDistancia();
        if (d > 0 && d <= distanciaObstaculo) {
          return false;
        }
      }

      posAtualPeEsq = map(i, 0, maxPassosPes, peEsqIni, peEsqAlvo);
      posAtualPeDir = map(i, 0, maxPassosPes, peDirIni, peDirAlvo);

      peEsquerdo.write(posAtualPeEsq);
      peDireito.write(posAtualPeDir);

      delay(5);
    }
  }

  // --- FASE 2: Movimento das Coxas ---
  int maxPassosCoxas = max((int)abs(coxaEsqAlvo - posAtualCoxaEsq), (int)abs(coxaDirAlvo - posAtualCoxaDir));

  if (maxPassosCoxas > 0) {
    int coxaEsqIni = posAtualCoxaEsq;
    int coxaDirIni = posAtualCoxaDir;

    for (int i = 0; i <= maxPassosCoxas; i++) {
      if (checarObstaculo && (i % 5 == 0)) {
        float d = lerDistancia();
        if (d > 0 && d <= distanciaObstaculo) {
          return false;
        }
      }

      posAtualCoxaEsq = map(i, 0, maxPassosCoxas, coxaEsqIni, coxaEsqAlvo);
      posAtualCoxaDir = map(i, 0, maxPassosCoxas, coxaDirIni, coxaDirAlvo);

      coxaEsquerda.write(posAtualCoxaEsq);
      coxaDireita.write(posAtualCoxaDir);

      delay(5);
    }
  }

  return true;
}

// Executa apenas o movimento fluido do pescoço até o ângulo alvo
bool moverPescoco(int alvo) {
  int maxPassos = abs(alvo - posAtualPescoco);

  if (maxPassos > 0) {
    int inicio = posAtualPescoco;

    for (int i = 0; i <= maxPassos; i++) {
      posAtualPescoco = map(i, 0, maxPassos, inicio, alvo);
      pescoco.write(posAtualPescoco);
      delay(10); // Ajuste a velocidade do pescoço aqui (menor = mais rápido)
    }
  }
  return true;
}
