#!/usr/bin/env python3
"""
ESP32 电子书阅读器 — PC 端串口控制界面
协议: w=上滚 s=下滚 空格=确认 b=返回 p=长按(开关机)
"""

import serial
import serial.tools.list_ports
import tkinter as tk
from tkinter import ttk, messagebox
import threading
import time

class ESP32Controller:
    def __init__(self, root):
        self.root = root
        self.root.title("ESP32 电子书控制器")
        self.root.geometry("420x540")
        self.root.resizable(False, False)
        self.root.configure(bg="#1e1e2e")

        self.ser = None
        self.running = False

        # 颜色主题
        self.bg      = "#1e1e2e"
        self.frameBg = "#282840"
        self.fg      = "#cdd6f4"
        self.accent  = "#89b4fa"
        self.green   = "#a6e3a1"
        self.red     = "#f38ba8"
        self.dim     = "#6c7086"

        self.root.configure(bg=self.bg)
        self._build_ui()
        self._refresh_ports()
        self.root.protocol("WM_DELETE_WINDOW", self._on_close)

    # ── UI ──────────────────────────────────────────────
    def _build_ui(self):
        # ── 串口设置 ──
        top = tk.Frame(self.root, bg=self.bg)
        top.pack(pady=12, padx=16, fill="x")

        tk.Label(top, text="串口设置", bg=self.bg, fg=self.accent,
                 font=("Microsoft YaHei UI", 11, "bold")).pack(anchor="w")

        row = tk.Frame(top, bg=self.bg)
        row.pack(fill="x", pady=6)

        tk.Label(row, text="端口", bg=self.bg, fg=self.fg,
                 font=("Microsoft YaHei UI", 10)).pack(side="left")
        self.portVar = tk.StringVar()
        self.portCb = ttk.Combobox(row, textvariable=self.portVar,
                                   width=12, state="readonly",
                                   font=("Consolas", 10))
        self.portCb.pack(side="left", padx=6)

        tk.Label(row, text="波特率", bg=self.bg, fg=self.fg,
                 font=("Microsoft YaHei UI", 10)).pack(side="left", padx=(12, 0))
        self.baudVar = tk.StringVar(value="115200")
        baudCb = ttk.Combobox(row, textvariable=self.baudVar, width=8,
                              values=["9600","19200","38400","57600","115200","460800"],
                              state="readonly", font=("Consolas", 10))
        baudCb.pack(side="left", padx=6)

        btnRow = tk.Frame(top, bg=self.bg)
        btnRow.pack(fill="x", pady=2)

        self.connBtn = tk.Button(btnRow, text="🔌 连接", command=self._toggle_connect,
                                 width=10, bg="#45475a", fg=self.fg,
                                 font=("Microsoft YaHei UI", 10),
                                 activebackground=self.accent,
                                 relief="flat", cursor="hand2")
        self.connBtn.pack(side="left")

        self.statusLbl = tk.Label(btnRow, text="● 未连接", bg=self.bg,
                                  fg=self.red, font=("Microsoft YaHei UI", 10))
        self.statusLbl.pack(side="left", padx=12)

        self.refreshBtn = tk.Button(btnRow, text="🔄", command=self._refresh_ports,
                                    width=3, bg="#45475a", fg=self.fg,
                                    relief="flat", cursor="hand2")
        self.refreshBtn.pack(side="right")

        # ── 分隔 ──
        tk.Frame(self.root, bg=self.dim, height=1).pack(fill="x", padx=20)

        # ── 方向键 ──
        pad = tk.Frame(self.root, bg=self.bg)
        pad.pack(pady=16)

        # 上
        self.upBtn = tk.Button(pad, text="▲  上翻", command=lambda: self.send('w'),
                               width=14, height=2, bg="#313244", fg=self.fg,
                               font=("Microsoft YaHei UI", 12, "bold"),
                               activebackground=self.accent,
                               relief="flat", cursor="hand2")
        self.upBtn.grid(row=0, column=1, padx=4, pady=4)

        # 左 (返回) + 确认 + 右 (空占位)
        self.backBtn = tk.Button(pad, text="◀  返回", command=lambda: self.send('b'),
                                 width=10, height=2, bg="#45475a", fg=self.red,
                                 font=("Microsoft YaHei UI", 12, "bold"),
                                 activebackground=self.red,
                                 relief="flat", cursor="hand2")
        self.backBtn.grid(row=1, column=0, padx=4, pady=4)

        self.okBtn = tk.Button(pad, text="确认 ●", command=lambda: self.send(' '),
                               width=10, height=2, bg="#45475a", fg=self.green,
                               font=("Microsoft YaHei UI", 12, "bold"),
                               activebackground=self.green,
                               relief="flat", cursor="hand2")
        self.okBtn.grid(row=1, column=1, padx=4, pady=4)

        self.placeholder = tk.Frame(pad, width=100, bg=self.bg)
        self.placeholder.grid(row=1, column=2, padx=4, pady=4)

        # 下
        self.downBtn = tk.Button(pad, text="▼  下翻", command=lambda: self.send('s'),
                                 width=14, height=2, bg="#313244", fg=self.fg,
                                 font=("Microsoft YaHei UI", 12, "bold"),
                                 activebackground=self.accent,
                                 relief="flat", cursor="hand2")
        self.downBtn.grid(row=2, column=1, padx=4, pady=4)

        # ── 电源按钮 ──
        pwrFrame = tk.Frame(self.root, bg=self.bg)
        pwrFrame.pack(pady=4)

        self.pwrBtn = tk.Button(pwrFrame, text="⏻  开关机 (长按)", command=lambda: self.send('p'),
                                width=18, height=2, bg="#a6adc8", fg="#1e1e2e",
                                font=("Microsoft YaHei UI", 10, "bold"),
                                activebackground=self.red,
                                relief="flat", cursor="hand2")
        self.pwrBtn.pack()

        # ── 快捷键提示 ──
        tk.Frame(self.root, bg=self.dim, height=1).pack(fill="x", padx=20, pady=8)

        tip = tk.Frame(self.root, bg=self.bg)
        tip.pack(padx=16, fill="x")
        tk.Label(tip, text="⌨ 键盘快捷键",
                 bg=self.bg, fg=self.accent,
                 font=("Microsoft YaHei UI", 10, "bold")).pack(anchor="w")

        keys = [
            ("W / ↑      上翻", "S / ↓      下翻"),
            ("空格 / Enter  确认", "B / ←      返回"),
            ("P              开关机", "Esc          退出"),
        ]
        for k in keys:
            rowF = tk.Frame(tip, bg=self.bg)
            rowF.pack(fill="x")
            tk.Label(rowF, text=k[0], bg=self.bg, fg=self.dim,
                     font=("Consolas", 9)).pack(side="left", padx=(0, 40))
            tk.Label(rowF, text=k[1], bg=self.bg, fg=self.dim,
                     font=("Consolas", 9)).pack(side="left")

        # ── 日志 ──
        tk.Frame(self.root, bg=self.dim, height=1).pack(fill="x", padx=20, pady=4)

        logF = tk.Frame(self.root, bg=self.bg)
        logF.pack(padx=16, pady=(0, 8), fill="both", expand=True)

        tk.Label(logF, text="📋 操作记录", bg=self.bg, fg=self.accent,
                 font=("Microsoft YaHei UI", 10, "bold")).pack(anchor="w")

        self.logText = tk.Text(logF, height=6, bg="#11111b", fg=self.dim,
                               font=("Consolas", 9), relief="flat",
                               borderwidth=4, state="disabled", wrap="none")
        self.logText.pack(fill="both", expand=True, pady=4)

        # ── 绑定键盘 ──
        self.root.bind("<Up>",    lambda e: self.send('w'))
        self.root.bind("<Down>",  lambda e: self.send('s'))
        self.root.bind("<Left>",  lambda e: self.send('b'))
        self.root.bind("<Return>",lambda e: self.send(' '))
        self.root.bind("<space>", lambda e: self.send(' '))
        self.root.bind("<Escape>",lambda e: self._on_close())
        self.root.bind("<w>",     lambda e: self.send('w'))
        self.root.bind("<s>",     lambda e: self.send('s'))
        self.root.bind("<b>",     lambda e: self.send('b'))
        self.root.bind("<p>",     lambda e: self.send('p'))
        self.root.bind("<W>",     lambda e: self.send('w'))
        self.root.bind("<S>",     lambda e: self.send('s'))
        self.root.bind("<B>",     lambda e: self.send('b'))
        self.root.bind("<P>",     lambda e: self.send('p'))

    # ── 串口操作 ────────────────────────────────────────
    def _refresh_ports(self):
        ports = [p.device for p in serial.tools.list_ports.comports()]
        self.portCb["values"] = ports
        if ports:
            # 优先选 COM3 (通常是 ESP32)
            if "COM3" in ports:
                self.portVar.set("COM3")
            else:
                self.portVar.set(ports[0])

    def _toggle_connect(self):
        if self.ser and self.ser.is_open:
            self._disconnect()
        else:
            self._connect()

    def _connect(self):
        port = self.portVar.get()
        if not port:
            messagebox.showwarning("提示", "请先选择一个串口")
            return
        try:
            self.ser = serial.Serial(port, int(self.baudVar.get()), timeout=0.1)
            self.running = True
            self.connBtn.configure(text="🔌 断开", bg=self.red)
            self.statusLbl.configure(text="● 已连接", fg=self.green)
            self._log(f"已连接到 {port} @ {self.baudVar.get()}")
        except Exception as e:
            self._log(f"连接失败: {e}")

    def _disconnect(self):
        self.running = False
        time.sleep(0.1)
        if self.ser:
            self.ser.close()
            self.ser = None
        self.connBtn.configure(text="🔌 连接", bg="#45475a")
        self.statusLbl.configure(text="● 未连接", fg=self.red)
        self._log("已断开连接")

    def send(self, char):
        """发送单字符命令到 ESP32"""
        if not self.ser or not self.ser.is_open:
            self._log("⚠ 未连接，无法发送")
            return
        try:
            self.ser.write(char.encode())
            self.ser.flush()
            name = {"w":"上翻","s":"下翻"," ":"确认","b":"返回","p":"开关机"}.get(char, f"'{char}'")
            self._log(f"发送 → {name}")
        except Exception as e:
            self._log(f"发送失败: {e}")

    def _log(self, msg):
        self.logText.configure(state="normal")
        ts = time.strftime("%H:%M:%S")
        self.logText.insert("end", f"[{ts}] {msg}\n")
        self.logText.see("end")
        self.logText.configure(state="disabled")

    def _on_close(self):
        self._disconnect()
        self.root.destroy()


if __name__ == "__main__":
    root = tk.Tk()
    app = ESP32Controller(root)
    root.mainloop()
