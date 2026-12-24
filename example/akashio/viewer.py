#!/usr/bin/env python3
"""Optional desktop viewer for AKASHIO's actual persistent uSolaris2 renderer."""
import argparse, dataclasses, math, pathlib, queue, struct, subprocess, tempfile, threading, time

def add(a,b): return tuple(x+y for x,y in zip(a,b))
def mul(a,s): return tuple(x*s for x in a)
def dot(a,b): return sum(x*y for x,y in zip(a,b))
def cross(a,b): return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def norm(a):
    l=math.sqrt(dot(a,a))
    if l<1e-8: raise ValueError("degenerate camera")
    return mul(a,1/l)
def rotate(v,axis,angle):
    axis=norm(axis); c,s=math.cos(angle),math.sin(angle)
    return add(add(mul(v,c),mul(cross(axis,v),s)),mul(axis,dot(axis,v)*(1-c)))

@dataclasses.dataclass(frozen=True)
class Camera:
    name:str
    eye:tuple
    forward:tuple
    up:tuple
    fov:float
    def request(self):
        return "pose "+" ".join(f"{x:.9g}" for x in (*self.eye,*self.forward,*self.up,self.fov))+"\n"
    def move(self,d): return dataclasses.replace(self,eye=add(self.eye,d))
    def look(self,yaw,pitch):
        f=norm(rotate(self.forward,(0.,0.,1.),yaw))
        r=norm(cross(f,(0.,0.,1.)))
        candidate=norm(rotate(f,r,pitch))
        if abs(candidate[2])<.994: f=candidate
        return dataclasses.replace(self,forward=f,up=norm(cross(norm(cross(f,(0.,0.,1.))),f)))

def read_cameras(path):
    with pathlib.Path(path).open("rb") as f:
        magic,mats,tris,count=struct.unpack("<8sIII",f.read(20))
        if magic!=b"AKUS2V01" or not (0<count<1024) or mats>65535:
            raise ValueError("unsupported scene.bin")
        f.seek(184*mats,1)
        cameras=[]
        for _ in range(count):
            name,*v=struct.unpack("<96s10f",f.read(136))
            if not all(math.isfinite(x) for x in v) or not 0<v[9]<math.pi: raise ValueError("invalid camera")
            cameras.append(Camera(name.split(b'\0',1)[0].decode("utf-8","replace"),tuple(v[:3]),norm(v[3:6]),norm(v[6:9]),v[9]))
        return cameras

class Renderer:
    """One persistent process, no overlapping renders. UI coalesces pending poses."""
    def __init__(self,exe,assets,prefix,w,h):
        self.work=tempfile.TemporaryDirectory(prefix="akashio-us2-")
        self.output=pathlib.Path(self.work.name)/"frame.ppm"
        self.log=pathlib.Path(self.work.name)/"renderer.log"
        self.log_file=self.log.open("w+",encoding="utf-8")
        self.todo=queue.Queue(); self.events=queue.Queue(); self.closing=threading.Event()
        self.process=subprocess.Popen(
            [str(exe),str(assets),prefix,str(w),str(h),str(self.output),"stream"],
            stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=self.log_file,
            text=True,encoding="utf-8",errors="replace",bufsize=1)
        self.thread=threading.Thread(target=self.run,daemon=True); self.thread.start()
    def run(self):
        try:
            while not self.closing.is_set():
                raw=self.process.stdout.readline()
                if not raw: raise RuntimeError(f"renderer stopped (exit {self.process.poll()})")
                line=raw.strip()
                if line=="READY": self.events.put(("ready",None))
                elif line.startswith("FRAME "):
                    elapsed=float(line[6:].strip().split()[0]); frame=self.output.read_bytes()
                    if not frame.startswith(b"P6"): raise RuntimeError("invalid PPM frame")
                    self.events.put(("frame",(elapsed,frame)))
                else: continue
                cam=self.todo.get()
                if cam is None or self.closing.is_set(): break
                self.process.stdin.write(cam.request()); self.process.stdin.flush()
        except Exception as e:
            if not self.closing.is_set():
                try: tail=self.log.read_text(encoding="utf-8",errors="replace")[-3000:]
                except OSError: tail=""
                self.events.put(("error",f"{e}\n{tail}"))
        finally:
            if not self.closing.is_set() and self.process.poll() is None: self.process.terminate()
    def submit(self,camera): self.todo.put(camera)
    def close(self):
        if self.closing.is_set(): return
        self.closing.set(); self.todo.put(None)
        if self.process.poll() is None:
            try: self.process.stdin.write("quit\n");self.process.stdin.flush()
            except (BrokenPipeError,OSError): pass
            try: self.process.wait(.5)
            except subprocess.TimeoutExpired:
                self.process.terminate()
                try: self.process.wait(1)
                except subprocess.TimeoutExpired: self.process.kill();self.process.wait()
        self.thread.join(timeout=.5)
        self.process.stdin.close();self.process.stdout.close()
        self.log_file.close();self.work.cleanup()

def protocol_test(exe,assets,initial,w,h,timeout):
    """Headless smoke test: two different poses against a single real renderer."""
    cam1=initial.move(mul(norm(cross(initial.forward,initial.up)),1.25)).look(.10,0.)
    renderer=Renderer(exe,assets,initial.name,w,h)
    try:
        start=time.monotonic(); frames=[]
        while len(frames)<2:
            remaining=timeout-(time.monotonic()-start)
            if remaining<=0: raise TimeoutError("stream test timed out")
            event,data=renderer.events.get(timeout=remaining)
            if event=="error": raise RuntimeError(data)
            if event=="ready": renderer.submit(initial)
            elif event=="frame":
                elapsed,raw=data; frames.append(raw)
                print(f"FRAME {len(frames)}: {elapsed:.3f}s, {len(raw):,} bytes")
                if len(frames)==1: renderer.submit(cam1)
        if frames[0]==frames[1]: raise AssertionError("camera change did not change image")
        print("PASS: two distinct frames rendered by one persistent process.")
    finally: renderer.close()

def run_gui(exe,assets,initial,cameras,w,h):
    import tkinter as tk
    from tkinter import ttk,filedialog,messagebox
    root=tk.Tk();root.title("AKASHIO 2050 | uSolaris2 Viewer");root.configure(bg="#14202a")
    renderer=Renderer(exe,assets,initial.name,w,h)
    current=initial;keys=set();ready=False;busy=True;dirty=True
    last=time.monotonic();photo=None;frame_bytes=None;drag=None
    header=ttk.Frame(root,padding=10);header.pack(fill="x")
    ttk.Label(header,text="AKASHIO 2050 / uSolaris2",font=("TkDefaultFont",13,"bold")).pack(side="left")
    ttk.Button(header,text="Save PPM frame",command=lambda:save_image()).pack(side="right")
    canvas=tk.Label(root,bg="#080d12",fg="#afc3d1",text="Loading scene and shadow maps…",anchor="center")
    canvas.pack(padx=10,pady=(0,8))
    controls=ttk.Frame(root,padding=(10,4));controls.pack(fill="x")
    choice=ttk.Combobox(controls,values=[c.name for c in cameras],state="readonly",width=45)
    choice.set(initial.name);choice.pack(side="left",fill="x",expand=True)
    ttk.Button(controls,text="Reset view",command=lambda:select_camera()).pack(side="left",padx=8)
    status=tk.StringVar(value="Starting renderer…")
    ttk.Label(root,textvariable=status,padding=(10,6)).pack(fill="x")
    ttk.Label(root,text="WASD move · Q/E down/up · arrows or drag to look · Shift faster",padding=(10,6)).pack(fill="x")
    def save_image():
        if frame_bytes is None:return
        target=filedialog.asksaveasfilename(title="Save latest uSolaris2 frame",defaultextension=".ppm",filetypes=[("PPM image","*.ppm")])
        if target:pathlib.Path(target).write_bytes(frame_bytes)
    def select_camera(event=None):
        nonlocal current,dirty
        current=next(c for c in cameras if c.name==choice.get());dirty=True;canvas.focus_set()
    choice.bind("<<ComboboxSelected>>",select_camera)
    def keydown(event):
        if event.widget==choice:return
        keys.add(event.keysym.lower())
        if event.keysym.lower() in {"w","a","s","d","q","e","left","right","up","down","shift_l","shift_r"}:return "break"
    def keyup(event):keys.discard(event.keysym.lower())
    root.bind("<KeyPress>",keydown);root.bind("<KeyRelease>",keyup)
    root.bind("<FocusOut>",lambda e:keys.clear())
    def mouse_down(event):
        nonlocal drag
        drag=(event.x,event.y);canvas.focus_set()
    def mouse_motion(event):
        nonlocal drag,current,dirty
        if drag is None:return
        dx,dy=event.x-drag[0],event.y-drag[1];drag=(event.x,event.y)
        if dx or dy:current=current.look(-dx*.003,-dy*.003);dirty=True
    def mouse_up(event):
        nonlocal drag
        drag=None
    canvas.bind("<ButtonPress-1>",mouse_down);canvas.bind("<B1-Motion>",mouse_motion);canvas.bind("<ButtonRelease-1>",mouse_up)
    def tick():
        nonlocal ready,busy,dirty,last,current,photo,frame_bytes
        now=time.monotonic();dt=min(.08,now-last);last=now
        f=current.forward;r=norm(cross(f,current.up));speed=4.0*(4 if {"shift_l","shift_r"} & keys else 1)*dt
        delta=add(add(mul(f,speed*(("w" in keys)-("s" in keys))),mul(r,speed*(("d" in keys)-("a" in keys)))),(0,0,speed*(("e" in keys)-("q" in keys))))
        yaw=dt*1.4*(("left" in keys)-("right" in keys));pitch=dt*1.4*(("up" in keys)-("down" in keys))
        if dot(delta,delta)>0:current=current.move(delta);dirty=True
        if yaw or pitch:current=current.look(yaw,pitch);dirty=True
        while True:
            try:event,data=renderer.events.get_nowait()
            except queue.Empty:break
            if event=="ready":ready=True;busy=False;dirty=True
            elif event=="frame":
                elapsed,frame_bytes=data
                photo=tk.PhotoImage(data=frame_bytes,format="PPM")
                canvas.configure(image=photo,text="");busy=False
                status.set(f"Last render: {elapsed:.2f}s | {w} × {h} | Software rendering")
            elif event=="error":
                status.set("Renderer stopped");messagebox.showerror("Renderer error",data)
                root.destroy();return
        if ready and not busy and dirty:
            renderer.submit(current);busy=True;dirty=False
            status.set(f"Rendering… | {w} × {h} | Coalescing camera changes")
        root.after(25,tick)
    root.protocol("WM_DELETE_WINDOW",root.destroy);root.after(25,tick)
    try:root.mainloop()
    finally:renderer.close()

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    here=pathlib.Path(__file__).resolve().parent
    parser.add_argument("--renderer",type=pathlib.Path,default=here/"akashio")
    parser.add_argument("--assets",type=pathlib.Path,default=here/"assets")
    parser.add_argument("--camera",default="KB 01")
    parser.add_argument("--width",type=int,default=640)
    parser.add_argument("--height",type=int,default=410)
    parser.add_argument("--test",action="store_true",help="headless two-pose protocol test")
    parser.add_argument("--timeout",type=float,default=180)
    args=parser.parse_args()
    if not (16<=args.width<=4096 and 16<=args.height<=4096):parser.error("dimensions out of range")
    args.renderer=args.renderer.resolve();args.assets=args.assets.resolve()
    cameras=read_cameras(args.assets/"scene.bin")
    initial=next((c for c in cameras if c.name.startswith(args.camera)),None)
    if initial is None:parser.error("unknown camera prefix: "+args.camera)
    if args.test:protocol_test(args.renderer,args.assets,initial,args.width,args.height,args.timeout)
    else:run_gui(args.renderer,args.assets,initial,cameras,args.width,args.height)
if __name__=="__main__":main()
