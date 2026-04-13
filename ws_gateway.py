import sys
import re
import json
import threading
import asyncio
import websockets
import subprocess

current_angles = {'X': 0, 'Y': 0, 'Z': 0}
log_queue = [] # 新增：用于缓存底层的原生日志

# 将 QEMU 作为子进程启动
qemu_cmd = [
    "qemu-system-riscv32", "-nographic", "-machine", "virt", "-net", "none",
    "-chardev", "stdio,id=con,mux=on", "-serial", "chardev:con",
    "-mon", "chardev=con,mode=readline", "-bios", "none", "-smp", "1",
    "-kernel", "build/RTOSDemo.axf"
]

try:
    qemu_process = subprocess.Popen(qemu_cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1)
except FileNotFoundError:
    print("Error: 无法启动 QEMU。")
    sys.exit(1)

def qemu_stdout_reader():
    global current_angles, log_queue
    log_buffer = ""
    while True:
        char = qemu_process.stdout.read(1)
        if not char: break
        
        sys.stdout.write(char)
        sys.stdout.flush()
        
        log_buffer += char
        if char == '\n':
            clean_line = log_buffer.strip()
            if clean_line:
                # 1. 将原汁原味的底层日志压入队列
                log_queue.append(clean_line)
            
            # 2. 正则提取坐标用于 3D 渲染
            match = re.search(r'\[Axis ([XYZ])\].*: (-?\d+)', clean_line)
            if match:
                current_angles[match.group(1)] = int(match.group(2))
            log_buffer = ""

threading.Thread(target=qemu_stdout_reader, daemon=True).start()

async def ws_handler(websocket):
    async def receive_command():
        async for message in websocket:
            try:
                data = json.loads(message)
                if "command" in data:
                    cmd_str = f"{data['command']}\r\n"
                    qemu_process.stdin.write(cmd_str)
                    qemu_process.stdin.flush()
            except Exception:
                pass

    async def broadcast_state():
        while True:
            try:
                # 发送遥测坐标
                await websocket.send(json.dumps({"type": "telemetry", "data": current_angles}))
                
                # 清空并发送积累的控制台日志
                while len(log_queue) > 0:
                    msg = log_queue.pop(0)
                    await websocket.send(json.dumps({"type": "log", "data": msg}))
                    
                await asyncio.sleep(0.02) # 50Hz
            except websockets.exceptions.ConnectionClosed:
                break

    await asyncio.gather(receive_command(), broadcast_state())

async def main():
    async with websockets.serve(ws_handler, "localhost", 8765):
        await asyncio.Future()

if __name__ == "__main__":
    print("RTOS Gateway Started...")
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        qemu_process.terminate()