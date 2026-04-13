import sys
import re
import math
import threading
import matplotlib.pyplot as plt
from mpl_toolkits.mplot3d import Axes3D
import matplotlib.animation as animation

# ==========================================
# 1. 工业级深色主题配置
# ==========================================
plt.style.use('dark_background')

# 连杆物理长度
L1, L2, L3 = 10, 20, 20 
current_angles = {'X': 0, 'Y': 0, 'Z': 0}

fig = plt.figure(figsize=(10, 8))
fig.canvas.manager.set_window_title('FreeRTOS 实体机械臂数字孪生')
ax = fig.add_subplot(111, projection='3d')

# ==========================================
# 2. 线程安全的 QEMU 管道读取 (解决卡死)
# ==========================================
log_buffer = ""
def read_qemu_output():
    global current_angles, log_buffer
    while True:
        char = sys.stdin.read(1)
        if not char: break
        
        # 强制回显到终端
        sys.stdout.write(char)
        sys.stdout.flush()
        
        log_buffer += char
        if char == '\n':
            # 抓取 RTOS 同步角度
            match = re.search(r'\[Axis ([XYZ])\].*: (-?\d+)', log_buffer)
            if match:
                axis = match.group(1)
                val = int(match.group(2))
                current_angles[axis] = val
            log_buffer = ""

t = threading.Thread(target=read_qemu_output, daemon=True)
t.start()

# ==========================================
# 3. 实体级 3D 渲染与运动学解算
# ==========================================
def update_graph(frame):
    ax.clear()
    
    # 固定视角与工业网格
    ax.set_xlim(-40, 40)
    ax.set_ylim(-40, 40)
    ax.set_zlim(0, 50)
    ax.set_xlabel('Base (X)')
    ax.set_ylabel('Depth (Y)')
    ax.set_zlabel('Height (Z)')
    ax.set_title('Digital Twin: RTOS Solid Robot Arm', color='cyan', fontsize=16, pad=20)

    # 隐藏丑陋的背景墙壁颜色
    ax.xaxis.set_pane_color((0.1, 0.1, 0.1, 1.0))
    ax.yaxis.set_pane_color((0.1, 0.1, 0.1, 1.0))
    ax.zaxis.set_pane_color((0.1, 0.1, 0.1, 1.0))

    # --- 正运动学矩阵解算 ---
    theta_base = math.radians(current_angles['X'])
    theta_shoulder = math.radians(current_angles['Y'])
    theta_elbow = math.radians(current_angles['Z'])

    x0, y0, z0 = 0, 0, 0
    x1, y1, z1 = 0, 0, L1
    
    r2 = L2 * math.cos(theta_shoulder)
    z2 = z1 + L2 * math.sin(theta_shoulder)
    x2 = r2 * math.sin(theta_base)
    y2 = r2 * math.cos(theta_base)

    global_pitch = theta_shoulder + theta_elbow
    r3 = r2 + L3 * math.cos(global_pitch)
    z3 = z2 + L3 * math.sin(global_pitch)
    x3 = r3 * math.sin(theta_base)
    y3 = r3 * math.cos(theta_base)

    # --- 绘制“实体”机械臂 (核心视觉欺骗技术) ---
    # 利用极粗的线条 (linewidth=20) 和圆润端点 (solid_capstyle) 模拟 3D 金属圆柱体
    
    # 1. 粗壮的底座 (深灰色)
    ax.plot([x0, x1], [y0, y1], [z0, z1], color='#555555', linewidth=20, solid_capstyle='round')
    
    # 2. 强壮的大臂 (深青色)
    ax.plot([x1, x2], [y1, y2], [z1, z2], color='#008888', linewidth=16, solid_capstyle='round')
    
    # 3. 灵活的小臂 (亮青色)
    ax.plot([x2, x3], [y2, y3], [z2, z3], color='#00FFFF', linewidth=12, solid_capstyle='round')

    # --- 绘制机械结构细节 ---
    # 红色高亮球形关节 (zorder=5 确保渲染在最上层)
    ax.scatter([x1, x2], [y1, y2], [z1, z2], color='#FF0055', s=400, zorder=5) 
    
    # 橙色方形末端抓手
    ax.scatter([x3], [y3], [z3], color='#FFAA00', marker='s', s=500, zorder=5)

    # --- 绘制底部环境 ---
    # 十字基准线
    ax.plot([-40, 40], [0, 0], [0, 0], color='gray', linestyle='--', linewidth=1)
    ax.plot([0, 0], [-40, 40], [0, 0], color='gray', linestyle='--', linewidth=1)
    # 动态地面阴影投影 (让机械臂显得悬浮在空中)
    ax.plot([x0, x3], [y0, y3], [0, 0], color='#333333', linestyle='-', linewidth=6)

ani = animation.FuncAnimation(fig, update_graph, interval=50, cache_frame_data=False)
plt.show()