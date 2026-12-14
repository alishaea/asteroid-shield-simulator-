# plots.py - makes all demo figures from the simulator output.
# Run after sim_cpu (and sim_gpu): python plots.py
import numpy as np, pandas as pd, matplotlib.pyplot as plt
from matplotlib.patches import Ellipse, Circle
plt.rcParams.update({"figure.dpi": 130, "font.size": 10})

# 1. Trajectory cloud: no deflection vs best deflection
tr = pd.read_csv("traj.csv")
fig, axes = plt.subplots(1, 2, figsize=(11, 5.2))
for ax, s, title in [(axes[0], 0, "No deflection"), (axes[1], 6, "Deflected: 20 m/s, 180 days before")]:
    th = np.linspace(0, 2*np.pi, 400)
    ax.plot(np.cos(th), np.sin(th), color="tab:blue", lw=1, label="Earth orbit")
    ax.scatter([0], [0], s=120, color="gold", zorder=5, label="Sun")
    d = tr[tr.strategy == s]
    for cid, g in d.groupby("clone"):
        hit = g.hit.iloc[0] == 1
        ax.plot(g.x, g.y, color="red" if hit else "grey", alpha=0.35 if hit else 0.15, lw=0.6)
    p = d.groupby("clone").hit.first().mean()
    ax.set_title(f"{title}\nsample impact rate = {p:.0%}")
    ax.set_aspect("equal"); ax.set_xlabel("x (AU)"); ax.set_ylabel("y (AU)")
    ax.plot([], [], color="red", label="hits Earth"); ax.plot([], [], color="grey", label="misses")
    ax.legend(loc="lower left", fontsize=8)
    # zoom box around the encounter so the spread of clones is visible
    ins = ax.inset_axes([0.6, 0.04, 0.38, 0.38])
    for cid, g in d.groupby("clone"):
        hit = g.hit.iloc[0] == 1
        ins.plot(g.x, g.y, color="red" if hit else "grey", alpha=0.5, lw=0.6)
    ins.plot(np.cos(th), np.sin(th), color="tab:blue", lw=1.5)
    ins.add_patch(Circle((1, 0), 0.001, color="tab:blue", alpha=0.3))   # Earth danger zone at impact time
    ins.set_xlim(0.992, 1.008); ins.set_ylim(-0.008, 0.008); ins.set_xticks([]); ins.set_yticks([])
    ins.set_title("zoom: Earth at impact time", fontsize=7)
plt.tight_layout(); plt.savefig("fig1_trajectories.png"); plt.close()

# 2. Uncertainty region of the starting position (which clones hit)
cl = pd.read_csv("clones_cpu.csv")
fig, axes = plt.subplots(1, 2, figsize=(11, 5))
for ax, s, title in [(axes[0], 0, "No deflection"), (axes[1], 6, "Deflected: 20 m/s, 180 days")]:
    d = cl[cl.strategy == s]
    x, y = d.dx0 * 1.496e8, d.dy0 * 1.496e8          # AU -> km
    ax.scatter(x[d.hit == 0], y[d.hit == 0], s=3, color="grey", alpha=0.5, label="miss")
    ax.scatter(x[d.hit == 1], y[d.hit == 1], s=3, color="red", alpha=0.6, label="impact")
    cov = np.cov(x, y); vals, vecs = np.linalg.eigh(cov)
    ang = np.degrees(np.arctan2(vecs[1, 1], vecs[0, 1]))
    for k in (1, 2, 3):
        ax.add_patch(Ellipse((x.mean(), y.mean()), 2*k*np.sqrt(vals[1]), 2*k*np.sqrt(vals[0]),
                             angle=ang, fill=False, ls="--", color="tab:blue"))
    ax.set_title(f"{title}: impact probability {d.hit.mean():.1%}")
    ax.set_xlabel("start offset x (km)"); ax.set_ylabel("start offset y (km)")
    ax.set_aspect("equal"); ax.legend(markerscale=4, fontsize=8)
plt.suptitle("Uncertainty in the starting position (1, 2, 3-sigma ellipses)")
plt.tight_layout(); plt.savefig("fig2_uncertainty.png"); plt.close()

# 3. Strategy comparison
sm = pd.read_csv("summary_cpu.csv")
labels = ["none" if r.dv_ms == 0 else f"{r.dv_ms:g} m/s\n{r.lead_days:g} d" for r in sm.itertuples()]
colors = ["red" if p > 0.10 else "orange" if p > 0.01 else "green" for p in sm.impact_prob]
plt.figure(figsize=(10, 4.5))
plt.bar(labels, sm.impact_prob * 100, color=colors)
plt.ylabel("Impact probability (%)"); plt.title("Deflection strategies compared (push size, days before impact)")
plt.tight_layout(); plt.savefig("fig3_strategies.png"); plt.close()

# 4. Performance: run time and speedup (answers the research question)
t = pd.read_csv("times.csv", names=["version", "N", "threads_or_block", "seconds"])
t = t.groupby(["version", "N"]).seconds.median().reset_index()   # median of repeats
fig, axes = plt.subplots(1, 2, figsize=(11, 4.5))
for v, c in [("serial", "tab:red"), ("openmp", "tab:blue"), ("cuda", "tab:green")]:
    d = t[t.version == v]
    if len(d): axes[0].plot(d.N, d.seconds, "o-", color=c, label=v)
axes[0].set_xscale("log"); axes[0].set_yscale("log")
axes[0].set_xlabel("Number of clones N"); axes[0].set_ylabel("Time (s)"); axes[0].set_title("Run time")
ser = t[t.version == "serial"].set_index("N").seconds
for v, c in [("openmp", "tab:blue"), ("cuda", "tab:green")]:
    d = t[t.version == v].set_index("N").seconds
    common = d.index.intersection(ser.index)
    if len(common): axes[1].plot(common, ser[common] / d[common], "o-", color=c, label=f"{v} vs serial")
axes[1].set_xscale("log"); axes[1].set_xlabel("Number of clones N"); axes[1].set_ylabel("Speedup (x)")
axes[1].set_title("Speedup over serial")
for ax in axes: ax.legend(); ax.grid(alpha=0.3, which="both")
plt.tight_layout(); plt.savefig("fig4_performance.png"); plt.close()
print("saved fig1-fig4")
