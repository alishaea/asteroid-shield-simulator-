# ai_rank.py - "AI extension": learns from the simulated clones, predicts impact
# probability for strategies that were NOT simulated, and ranks them.
# Run after sim_cpu: python ai_rank.py
import numpy as np, pandas as pd, matplotlib.pyplot as plt
from sklearn.neural_network import MLPClassifier
from sklearn.pipeline import make_pipeline
from sklearn.preprocessing import StandardScaler
from sklearn.metrics import accuracy_score, roc_auc_score

df = pd.read_csv("clones_cpu.csv")
feats = ["dv_ms", "lead_days", "dx0", "dy0", "dvx0", "dvy0"]

# Honest test: hide one whole strategy (10 m/s, 180 days) during training
test_mask = (df.dv_ms == 10) & (df.lead_days == 180)
# Small neural network (smooth predictions between the simulated strategies)
model = make_pipeline(StandardScaler(), MLPClassifier(hidden_layer_sizes=(32, 32), max_iter=500, random_state=0))
model.fit(df.loc[~test_mask, feats], df.loc[~test_mask, "hit"])
p_test = model.predict_proba(df.loc[test_mask, feats])[:, 1]
y_test = df.loc[test_mask, "hit"]
print(f"Unseen strategy 10 m/s @180 d: true impact prob {y_test.mean():.3f}, "
      f"predicted {p_test.mean():.3f}, accuracy {accuracy_score(y_test, p_test > 0.5):.3f}, "
      f"AUC {roc_auc_score(y_test, p_test):.3f}")

# Retrain on everything, then predict a grid of new strategies
model.fit(df[feats], df["hit"])
clones = df[df.strategy == 0][["dx0", "dy0", "dvx0", "dvy0"]].sample(2000, random_state=0, replace=True)
rows = []
for dv in np.arange(0, 21, 2.5):
    for lead in range(30, 331, 30):
        X = clones.assign(dv_ms=dv, lead_days=lead)[feats]
        rows.append((dv, lead, model.predict_proba(X)[:, 1].mean()))
grid = pd.DataFrame(rows, columns=["dv_ms", "lead_days", "pred_impact_prob"])

# Rank: lowest predicted risk first; ties broken by smaller push (cheaper), then shorter lead time
grid["pred_impact_prob"] = grid.pred_impact_prob.round(3)
rank = grid.sort_values(["pred_impact_prob", "dv_ms", "lead_days"]).reset_index(drop=True)
rank.index += 1
rank.to_csv("ranking.csv", index_label="rank")
print("\nTop 5 strategies:\n", rank.head(5).to_string())

from sklearn.inspection import permutation_importance
sub = df.sample(5000, random_state=0)
imp = permutation_importance(model, sub[feats], sub["hit"], n_repeats=3, random_state=0)
print("\nWhat matters most:\n", pd.Series(imp.importances_mean, index=feats).sort_values(ascending=False).round(3).to_string())

piv = grid.pivot(index="lead_days", columns="dv_ms", values="pred_impact_prob") * 100
plt.figure(figsize=(7, 5))
plt.imshow(piv, origin="lower", aspect="auto", cmap="RdYlGn_r", interpolation="bilinear",
           extent=[piv.columns.min(), piv.columns.max(), piv.index.min(), piv.index.max()])
plt.colorbar(label="Predicted impact probability (%)")
plt.xlabel("Push size (m/s)"); plt.ylabel("Days before impact")
plt.title("AI prediction for untested strategies")
plt.tight_layout(); plt.savefig("fig5_ai_heatmap.png")
print("saved ranking.csv and fig5_ai_heatmap.png")
