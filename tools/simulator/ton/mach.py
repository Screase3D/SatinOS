import lameenc, numpy as np, struct, os, wave
os.makedirs("sd/Musik/Albüm",exist_ok=True)
def ton(hz,s,f,k):
    t=np.arange(int(hz*s))/hz; x=(12000*np.sin(2*np.pi*f*t)).astype(np.int16); return np.repeat(x[:,None],k,1)
def mp3(n,hz,s,f,k,br,tag=b"",vbr=False):
    e=lameenc.Encoder(); e.set_bit_rate(br); e.set_in_sample_rate(hz); e.set_channels(k); e.set_quality(5)
    if vbr: e.set_vbr(4); e.set_vbr_quality(4)
    open(n,"wb").write(tag+e.encode(ton(hz,s,f,k).tobytes())+e.flush())
def feld(i,b,v): return i+(struct.pack(">I",len(b)) if v==3 else bytes([0,0,len(b)>>7,len(b)&127]))+b"\0\0"+b
def id3(v,fs,pad=200):
    b=b"".join(fs)+b"\0"*pad; n=len(b); return b"ID3"+bytes([v,0,0,n>>21&127,n>>14&127,n>>7&127,n&127])+b
mp3("sd/Musik/Albüm/a stereo.mp3",44100,20,440,2,128,id3(3,[feld(b"APIC",b"\0"*50000,3),feld(b"TIT2",b"\1"+"Übermut".encode("utf-16"),3),feld(b"TPE1",b"\0"+"Käse".encode("latin1"),3)]))
mp3("sd/Musik/Albüm/b mono.mp3",22050,12,300,1,64,id3(4,[feld(b"TIT2",b"\3"+"Zwölf €".encode(),4)]))
mp3("sd/Musik/c vbr 48k.MP3",48000,30,1000,2,160,vbr=True)
for n,w,hz,k in (("d wav16",2,44100,2),("e wav8",1,8000,1),("f mono16k",2,16000,1)):
    o=wave.open(f"sd/Musik/{n}.wav","wb"); o.setnchannels(k); o.setsampwidth(w); o.setframerate(hz); o.writeframes(ton(hz,5,500,k).tobytes()); o.close()
open("sd/Musik/g kaputt.mp3","wb").write(os.urandom(300000)); open("sd/Musik/h leer.mp3","wb")
open("sd/Musik/i kurz.wav","wb").write(b"RIFF")
