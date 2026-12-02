"""Read-only Mac observer. Runtime data belongs in a private, ignored log directory.

No configuration, MQTT publication, device poll command, reboot or OTA calls.
"""
import argparse
import asyncio
import datetime as dt
import fcntl
import ipaddress
import json
import os
from pathlib import Path
import re
import signal
import socket
import stat
import sys
import time

ESCAPE = re.compile(r"\x1b\[[0-9;]*[A-Za-z]")
SECRET_KEYS = {"csrf", "token", "password", "passwd", "sid", "session_id", "access_token"}
SECRET_TEXT = re.compile(r"(?i)(\b(?:password|passwd|sid|token|csrf|response)\s*[=:]\s*)[^\s&\"<>]+")

def scrub(value):
    if isinstance(value, dict):
        return {k: scrub(v) for k, v in value.items()
                if k.lower() not in SECRET_KEYS and not k.lower().endswith(("_password", "_token"))}
    if isinstance(value, list):
        return [scrub(v) for v in value]
    if isinstance(value, str):
        if re.search(r"(?i)\b(?:password|passwd|sid|token|csrf|response)\s*[=:]",value):
            return "[REDACTED sensitive text]"
        return SECRET_TEXT.sub(r"\1[REDACTED]", value)
    return value

class Sink:
    """One event-loop writer, strict size bound including resumed files."""
    def __init__(self, directory, max_bytes=10*1024*1024, files=10):
        if max_bytes < 1024 or not 1 <= files <= 100:
            raise ValueError("Invalid rotation bounds")
        self.directory = Path(directory)
        self.directory.mkdir(mode=0o700, parents=True, exist_ok=True)
        os.chmod(self.directory, 0o700)
        self.max_bytes, self.files = max_bytes, files
        self.path = self.directory / "observer.jsonl"
        if self.path.is_symlink():
            raise ValueError("Refusing symlink logfile")
        for candidate in [self.path]+list(self.directory.glob("observer.*.jsonl")):
            if not candidate.exists() and not candidate.is_symlink(): continue
            if not stat.S_ISREG(candidate.lstat().st_mode): raise ValueError("Refusing non-regular logfile")
            match=re.fullmatch(r"observer\.(\d+)\.jsonl",candidate.name)
            if match and int(match[1])>=files: candidate.unlink();continue
            if candidate.stat().st_size>max_bytes:
                with candidate.open("rb") as old:
                    old.seek(-max_bytes,os.SEEK_END);tail=old.read(max_bytes)
                tail=tail.partition(b"\n")[2]
                fd=os.open(candidate,os.O_WRONLY|os.O_TRUNC|os.O_NOFOLLOW)
                with os.fdopen(fd,"wb") as trimmed: trimmed.write(tail)
        self.handle = None
        self.open()
    def open(self):
        fd=os.open(self.path, os.O_CREAT|os.O_WRONLY|os.O_APPEND|os.O_NOFOLLOW, 0o600)
        os.fchmod(fd,0o600)
        self.handle=os.fdopen(fd,"ab",buffering=0)
        self.size=self.path.stat().st_size
    def write(self, kind, **values):
        entry={"utc":dt.datetime.now(dt.timezone.utc).isoformat(),
               "monotonic_ns":time.monotonic_ns(),"kind":kind,**scrub(values)}
        raw=(json.dumps(entry,ensure_ascii=False,separators=(",",":"))+"\n").encode()
        if len(raw)>min(self.max_bytes,32768):
            raw=(json.dumps({"utc":entry["utc"],"monotonic_ns":entry["monotonic_ns"],
                            "kind":"record_truncated","source":kind,"bytes":len(raw)})+"\n").encode()
        if self.size+len(raw)>self.max_bytes:
            self.handle.close()
            for i in range(self.files-1,0,-1):
                dst=self.directory/f"observer.{i}.jsonl"
                src=self.path if i==1 else self.directory/f"observer.{i-1}.jsonl"
                if dst.is_symlink() or src.is_symlink():
                    raise ValueError("Refusing symlink in rotation")
                if i==self.files-1 and dst.exists(): dst.unlink()
                if src.exists(): src.replace(dst)
            if self.files==1: self.path.unlink(missing_ok=True)
            self.open()
        self.handle.write(raw);self.size+=len(raw)
    def close(self):
        self.handle.close()

async def command(*args, timeout=5):
    process=await asyncio.create_subprocess_exec(*args,stdout=asyncio.subprocess.PIPE,stderr=asyncio.subprocess.PIPE)
    try:
        out,err=await asyncio.wait_for(process.communicate(),timeout)
        return process.returncode,out,err.decode(errors="replace")[:500]
    finally:
        if process.returncode is None:
            process.kill();await process.communicate()

async def http_probe(host, path, interface=None):
    if path not in {"status","diagnostics","firmware"}:
        raise ValueError("Only read-only diagnostic endpoints are allowed")
    argv=["curl","--noproxy","*","--silent","--show-error","--connect-timeout","2",
          "--max-time","4","--max-filesize","65536","--proto","=http",
          "--write-out","\n__METRICS__%{http_code} %{time_connect} %{time_starttransfer} %{time_total}"]
    if interface: argv += ["--interface",interface]
    argv += [f"http://{ipaddress.IPv4Address(host)}/gateway/api/{path}"]
    code,out,error=await command(*argv,timeout=5)
    body,sep,metrics=out.rpartition(b"\n__METRICS__")
    result={"host":host,"endpoint":path,"exit":code,"error":error,"ok":False}
    if sep:
        parts=metrics.decode().split()
        result.update(status=int(parts[0]),connect_s=float(parts[1]),first_byte_s=float(parts[2]),total_s=float(parts[3]))
        if code==0 and result["status"]==200:
            try:
                result["data"]=scrub(json.loads(body));result["ok"]=True
            except (ValueError,UnicodeError): result["error"]="Invalid JSON"
    return result

async def tcp_probe(host,interface=None):
    started=time.monotonic()
    sock=socket.socket(socket.AF_INET,socket.SOCK_STREAM)
    try:
        sock.setblocking(False)
        if interface:
            if sys.platform!="darwin": raise ValueError("Interface binding currently supports macOS")
            sock.setsockopt(socket.IPPROTO_IP,25,socket.if_nametoindex(interface)) # Darwin IP_BOUND_IF
        await asyncio.wait_for(asyncio.get_running_loop().sock_connect(sock,(host,80)),2)
        return {"host":host,"ok":True,"elapsed_s":time.monotonic()-started}
    except (OSError,asyncio.TimeoutError) as e:
        return {"host":host,"ok":False,"elapsed_s":time.monotonic()-started,"error":str(e) or "timeout"}
    finally: sock.close()

async def ping_probe(host,interface=None):
    argv=["/sbin/ping","-n","-c","1","-W","1000"]
    if interface: argv += ["-b",interface]
    code,out,error=await command(*argv,host,timeout=3)
    match=re.search(rb"time[=<]([0-9.]+) ms",out)
    return {"host":host,"ok":code==0,"rtt_ms":float(match[1]) if match else None,"error":error}

async def periodic(stop,sink,kind,interval,probe):
    while not stop.is_set():
        started=time.monotonic()
        try: sink.write(kind,**await probe())
        except asyncio.CancelledError: raise
        except Exception as e: sink.write("probe_error",probe=kind,error=str(e))
        remaining=max(0.1,interval-(time.monotonic()-started))
        try: await asyncio.wait_for(stop.wait(),remaining)
        except asyncio.TimeoutError: pass

async def serial_capture(stop,sink,port):
    import serial
    while not stop.is_set():
        stream=serial.Serial(port=None,baudrate=115200,timeout=0.25,exclusive=True)
        stream.dtr=False;stream.rts=False;stream.port=port
        try:
            stream.open();sink.write("serial_open",port=port,baud=115200)
            buffer=b""
            while not stop.is_set():
                data=await asyncio.to_thread(stream.read,1024)
                if not data: continue
                buffer+=data
                while b"\n" in buffer or len(buffer)>4096:
                    if b"\n" in buffer: line,buffer=buffer.split(b"\n",1)
                    else: line,buffer=buffer[:4096],buffer[4096:]
                    text=ESCAPE.sub("",line.decode(errors="replace").rstrip("\r"))
                    sink.write("serial",line=text[:4096])
                    if "gateway_diag:" in text and "{" in text:
                        try: sink.write("serial_diagnostics",data=json.loads(text[text.index("{"):]))
                        except ValueError: pass
            if buffer: sink.write("serial_partial",line=buffer.decode(errors="replace")[:4096])
        except (OSError,serial.SerialException) as e:
            sink.write("serial_error",port=port,error=str(e))
        finally: stream.close()
        try: await asyncio.wait_for(stop.wait(),5)
        except asyncio.TimeoutError: pass

async def run(args):
    sink=Sink(args.output,args.max_mib*1024*1024,args.files)
    lock=open(Path(args.output)/"observer.lock","a")
    fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
    (Path(args.output)/"observer.pid").write_text(str(os.getpid())+"\n")
    stop=asyncio.Event();loop=asyncio.get_running_loop()
    for sig in (signal.SIGINT,signal.SIGTERM): loop.add_signal_handler(sig,stop.set)
    sink.write("start",pid=os.getpid(),gateway=args.gateway,reference=args.reference,
               interface=args.interface,serial=args.serial,limit_bytes=args.max_mib*1024*1024*args.files)
    tasks=[]
    for host in [args.gateway]+args.reference:
        for kind,interval,fn in [("ping",5,ping_probe),("tcp",10,tcp_probe)]:
            tasks.append(asyncio.create_task(periodic(stop,sink,kind,interval,lambda h=host,f=fn:f(h,args.interface))))
    for endpoint,interval in [("status",10),("diagnostics",5),("firmware",60)]:
        tasks.append(asyncio.create_task(periodic(stop,sink,"http",interval,lambda e=endpoint:http_probe(args.gateway,e,args.interface))))
    if args.serial: tasks.append(asyncio.create_task(serial_capture(stop,sink,args.serial)))
    async def heartbeat():
        previous_wall=time.time();previous_mono=time.monotonic()
        while not stop.is_set():
            now=time.time();mono=time.monotonic()
            sink.write("observer_heartbeat",wall_gap_s=now-previous_wall,monotonic_gap_s=mono-previous_mono,
                       disk_free_bytes=__import__('shutil').disk_usage(args.output).free)
            previous_wall,previous_mono=now,mono
            try: await asyncio.wait_for(stop.wait(),5)
            except asyncio.TimeoutError: pass
    tasks.append(asyncio.create_task(heartbeat()))
    stopper=asyncio.create_task(stop.wait())
    try:
        done,_=await asyncio.wait([stopper]+tasks,timeout=args.duration or None,return_when=asyncio.FIRST_COMPLETED)
        stop.set()
        for task in done:
            if task is not stopper and task.exception():
                raise task.exception()
    finally:
        stop.set();stopper.cancel()
        results=await asyncio.gather(*tasks,return_exceptions=True)
        try:
            for result in results:
                if isinstance(result,BaseException): sink.write("task_error",error=str(result))
            sink.write("stop",pid=os.getpid())
        finally:
            sink.close();lock.close()
            (Path(args.output)/"observer.pid").unlink(missing_ok=True)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--gateway",required=True,type=lambda s:str(ipaddress.IPv4Address(s)))
    parser.add_argument("--reference",action="append",default=[],type=lambda s:str(ipaddress.IPv4Address(s)))
    parser.add_argument("--interface",help="macOS interface, e.g. en0; used for all network probes")
    parser.add_argument("--serial",help="Explicit /dev/cu.* port; never automatically select a device")
    parser.add_argument("--output",required=True,type=Path)
    parser.add_argument("--max-mib",type=int,default=10)
    parser.add_argument("--files",type=int,default=10)
    parser.add_argument("--duration",type=float,default=0,help="Seconds; zero means until SIGINT/SIGTERM")
    args=parser.parse_args()
    if args.serial:
        try: __import__('serial')
        except ImportError: parser.error("Serial capture requires pyserial==3.5")
    if args.interface: socket.if_nametoindex(args.interface)
    os.umask(0o077)
    asyncio.run(run(args))
if __name__=="__main__": main()
