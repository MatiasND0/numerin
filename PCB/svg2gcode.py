import tkinter as tk
from tkinter import filedialog, messagebox
from svgpathtools import svg2paths
import os
import math

# -------- LÓGICA --------

def path_to_points(path, step):
    length = path.length(error=1e-2)
    n = max(int(length / step), 2)

    pts = []
    for i in range(n):
        t = i / (n - 1)
        p = path.point(t)

        x = p.real
        y = -p.imag  # invertir eje Y

        pts.append((x, y))

    return pts


def filter_duplicate_paths(paths, step, tolerance=0.4):
    filtered = []
    centers = []

    def path_center(path):
        pts = path_to_points(path, step)
        xs = [p[0] for p in pts]
        ys = [p[1] for p in pts]
        return (sum(xs)/len(xs), sum(ys)/len(ys))

    for path in paths:
        try:
            c = path_center(path)
        except:
            continue

        duplicate = False
        for existing in centers:
            dist = math.hypot(c[0] - existing[0], c[1] - existing[1])
            if dist < tolerance:
                duplicate = True
                break

        if not duplicate:
            filtered.append(path)
            centers.append(c)

    return filtered


def compute_offset(paths, step, scale, bed_size=(220, 220)):
    all_x = []
    all_y = []

    for path in paths:
        pts = path_to_points(path, step)
        for x, y in pts:
            all_x.append(x * scale)
            all_y.append(y * scale)

    if not all_x or not all_y:
        return 0, 0

    min_x, max_x = min(all_x), max(all_x)
    min_y, max_y = min(all_y), max(all_y)

    center_x = (min_x + max_x) / 2
    center_y = (min_y + max_y) / 2

    bed_center_x = bed_size[0] / 2
    bed_center_y = bed_size[1] / 2

    dx = bed_center_x - center_x
    dy = bed_center_y - center_y

    return dx, dy


def compute_plot_bounds(paths, step, scale, dx=0, dy=0):
    all_x = []
    all_y = []

    for path in paths:
        pts = path_to_points(path, step)
        for x, y in pts:
            all_x.append(x * scale + dx)
            all_y.append(y * scale + dy)

    if not all_x or not all_y:
        return None

    return min(all_x), max(all_x), min(all_y), max(all_y)


def generate_gcode(svg_file, output_file, config):
    paths, _ = svg2paths(svg_file)

    # 🔥 eliminar contornos duplicados
    paths = filter_duplicate_paths(paths, config['step'])

    dx, dy = compute_offset(
        paths,
        config['step'],
        config['scale'],
        bed_size=(220, 220)
    )
    bounds = compute_plot_bounds(paths, config['step'], config['scale'], dx=dx, dy=dy)

    gcode = []
    gcode.append("G21 ; mm")
    gcode.append("G90 ; absolute")
    gcode.append(f"G0 Z{config['z_up']}")

    if bounds:
        min_x, max_x, min_y, max_y = bounds
        align_points = [
            ("P1/3", min_x, min_y),  # esquina inferior izquierda
            ("P2/3", max_x, min_y),  # esquina inferior derecha
            ("P3/3", min_x, max_y),  # esquina superior izquierda
        ]

        gcode.append("; --- centrado manual de placa (3 puntos) ---")
        for label, x, y in align_points:
            gcode.append(f"G0 X{x:.3f} Y{y:.3f}")
            gcode.append(f"M117 {label} presiona boton")
            gcode.append("M0")
            gcode.append(f"G1 Z{config['z_down']} F{config['feed']}")
            gcode.append("G4 P200")
            gcode.append(f"G0 Z{config['z_up']}")

        gcode.append("M117 Centrado listo")

    for path in paths:
        pts = path_to_points(path, config['step'])

        if len(pts) < 2:
            continue

        x0, y0 = pts[0]

        # mover sin dibujar
        gcode.append(
            f"G0 X{x0*config['scale'] + dx:.3f} Y{y0*config['scale'] + dy:.3f}"
        )

        # bajar marcador
        gcode.append(f"G1 Z{config['z_down']} F{config['feed']}")

        # dibujar
        for x, y in pts[1:]:
            gcode.append(
                f"G1 X{x*config['scale'] + dx:.3f} Y{y*config['scale'] + dy:.3f} F{config['feed']}"
            )

        # levantar
        gcode.append(f"G0 Z{config['z_up']}")

    gcode.append(f"G0 Z{config['z_up']}")

    with open(output_file, "w") as f:
        f.write("\n".join(gcode))


# -------- GUI --------

class App:
    def __init__(self, root):
        self.root = root
        self.root.title("SVG → G-code PCB Plotter")

        self.svg_file = ""
        self.output_file = ""

        # -------- BOTONES --------
        tk.Button(root, text="Seleccionar SVG", command=self.select_svg).pack(pady=5)
        self.label_svg = tk.Label(root, text="Sin archivo")
        self.label_svg.pack()

        tk.Button(root, text="Seleccionar salida (.gcode)", command=self.select_output).pack(pady=5)
        self.label_out = tk.Label(root, text="Sin destino")
        self.label_out.pack()

        # -------- PARÁMETROS --------
        self.z_up = self.create_entry("Z UP", "5")
        self.z_down = self.create_entry("Z DOWN", "0")
        self.feed = self.create_entry("Feedrate", "1500")
        self.scale = self.create_entry("Scale", "1.0")
        self.step = self.create_entry("Resolución (mm)", "0.2")

        # -------- GENERAR --------
        tk.Button(root, text="Generar G-code", command=self.run).pack(pady=10)

    def create_entry(self, label, default):
        frame = tk.Frame(self.root)
        frame.pack()

        tk.Label(frame, text=label, width=18, anchor="w").pack(side=tk.LEFT)
        entry = tk.Entry(frame, width=10)
        entry.insert(0, default)
        entry.pack(side=tk.LEFT)

        return entry

    def select_svg(self):
        file = filedialog.askopenfilename(filetypes=[("SVG files", "*.svg")])
        if file:
            self.svg_file = file
            self.label_svg.config(text=os.path.basename(file))

    def select_output(self):
        file = filedialog.asksaveasfilename(defaultextension=".gcode")
        if file:
            self.output_file = file
            self.label_out.config(text=os.path.basename(file))

    def get_config(self):
        return {
            "z_up": float(self.z_up.get()),
            "z_down": float(self.z_down.get()),
            "feed": float(self.feed.get()),
            "scale": float(self.scale.get()),
            "step": float(self.step.get())
        }

    def run(self):
        if not self.svg_file:
            messagebox.showerror("Error", "Seleccioná un SVG")
            return

        if not self.output_file:
            messagebox.showerror("Error", "Seleccioná archivo de salida")
            return

        try:
            config = self.get_config()
            generate_gcode(self.svg_file, self.output_file, config)
            messagebox.showinfo("OK", "G-code generado correctamente")
        except Exception as e:
            messagebox.showerror("Error", str(e))


# -------- MAIN --------

if __name__ == "__main__":
    root = tk.Tk()
    app = App(root)
    root.mainloop()
