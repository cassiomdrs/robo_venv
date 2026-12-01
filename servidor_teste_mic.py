import io
import struct
import wave
import serial
import speech_recognition as sr

PORTA_SERIAL = "COM7"
BAUD_RATE = 921600
SAMPLE_RATE = 16000
ARQUIVO_WAV = "captura.wav"

recognizer = sr.Recognizer()


def read_exact(ser: serial.Serial, size: int) -> bytes:
    buf = bytearray()
    while len(buf) < size:
        chunk = ser.read(size - len(buf))
        if not chunk:
            raise TimeoutError("Tempo esgotado lendo pacote de áudio da Serial.")
        buf.extend(chunk)
    return bytes(buf)


def build_wav_bytes(raw_pcm: bytes) -> bytes:
    wav_io = io.BytesIO()
    with wave.open(wav_io, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SAMPLE_RATE)
        wf.writeframes(raw_pcm)
    return wav_io.getvalue()


def transcribe_wav(wav_bytes: bytes) -> str:
    wav_io = io.BytesIO(wav_bytes)
    with sr.AudioFile(wav_io) as source:
        audio_data = recognizer.record(source)
    return recognizer.recognize_google(audio_data, language="pt-BR").strip()


def main():
    print(f"Abrindo {PORTA_SERIAL} a {BAUD_RATE} baud (feche o Monitor Serial da Arduino IDE)...")
    with serial.Serial(PORTA_SERIAL, BAUD_RATE, timeout=5) as ser:
        print("Pronto! Fale perto do microfone INMP441 para testar a transcrição...")
        while True:
            b = ser.read(1)
            if b != b"A":
                continue
            if ser.read(3) != b"UD0":
                continue

            byte_count = struct.unpack("<I", read_exact(ser, 4))[0]
            if byte_count <= 0 or byte_count > 500_000:
                continue

            raw_pcm = read_exact(ser, byte_count)
            end_marker = read_exact(ser, 4)
            if end_marker != b"END0":
                print("Pacote incompleto recebido na Serial.")
                continue

            wav_bytes = build_wav_bytes(raw_pcm)
            with open(ARQUIVO_WAV, "wb") as f:
                f.write(wav_bytes)

            try:
                texto = transcribe_wav(wav_bytes)
                if texto:
                    print(f'Você disse: "{texto}"')
                else:
                    print("(Áudio recebido, mas a fala não ficou clara para transcrição)")
            except sr.UnknownValueError:
                print("(Áudio recebido, mas a fala não ficou clara para transcrição)")
            except sr.RequestError as exc:
                print(f"Erro no serviço de transcrição: {exc}")
            except Exception as exc:
                print(f"Erro ao processar áudio: {exc}")


if __name__ == "__main__":
    main()
