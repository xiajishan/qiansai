import wave
import sys

SRC = 'e-bike.wav'
DST = 'e-bike_16k.wav'

with wave.open(SRC, 'rb') as wf_in:
    print(f"原始: sr={wf_in.getframerate()} ch={wf_in.getnchannels()} bits={wf_in.getsampwidth()*8}")
    frames = wf_in.readframes(wf_in.getnframes())

with wave.open(DST, 'wb') as wf_out:
    wf_out.setnchannels(1)
    wf_out.setsampwidth(2)
    wf_out.setframerate(16000)
    wf_out.writeframes(frames)

print(f"转换完成: {DST}  (16kHz / mono / 16bit)")
