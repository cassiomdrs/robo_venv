import io
import unicodedata
import wave
import numpy as np
import speech_recognition as sr
from flask import Flask, request

app = Flask(__name__)
recognizer = sr.Recognizer()
SAMPLE_RATE = 16000


def normalize_text(text: str) -> str:
    nfkd = unicodedata.normalize("NFKD", text.lower())
    without_accents = "".join(ch for ch in nfkd if not unicodedata.combining(ch))
    return " ".join(without_accents.split())


def pcm_to_wav_bytes(raw_pcm: bytes) -> bytes:
    samples = np.frombuffer(raw_pcm, dtype=np.int16)
    wav_io = io.BytesIO()
    with wave.open(wav_io, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SAMPLE_RATE)
        wf.writeframes(samples.tobytes())
    wav_io.seek(0)
    return wav_io.getvalue()


def transcribe_pcm(raw_pcm: bytes) -> str:
    wav_bytes = pcm_to_wav_bytes(raw_pcm)
    wav_io = io.BytesIO(wav_bytes)
    with sr.AudioFile(wav_io) as source:
        audio_data = recognizer.record(source)
    return recognizer.recognize_google(audio_data, language="pt-BR").strip()


def parse_color_command(spoken_text: str) -> str:
    norm = normalize_text(spoken_text)
    if "vermelh" in norm:
        return "VERMELHA"
    if "verd" in norm:
        return "VERDE"
    if "azul" in norm:
        return "AZUL"
    if "deslig" in norm or "apag" in norm:
        return "DESLIGAR"
    return "DESCONHECIDO"


@app.route("/process_voice", methods=["POST"])
def process_voice():
    raw_pcm = request.get_data()
    if not raw_pcm:
        return "", 400

    stage = request.headers.get("X-Stage", "command").strip().lower()

    try:
        spoken = transcribe_pcm(raw_pcm)
    except sr.UnknownValueError:
        spoken = ""
    except sr.RequestError as exc:
        print(f"Erro no servico de transcricao: {exc}")
        return "", 502

    norm = normalize_text(spoken)
    print(f"[{stage}] Transcrito: '{spoken}'")

    if stage == "wake":
        if "atencao" in norm:
            print("Palavra de ativacao 'atencao' detectada! Aguardando comando...")
            return "WAKE_OK", 200
        return "IGNORE", 200

    comando = parse_color_command(spoken)
    print(f"Comando interpretado: {comando}")
    return comando, 200


if __name__ == "__main__":
    app.run(host="0.0.0.0", port=8000)
