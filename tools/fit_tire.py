#!/usr/bin/env python3
"""Grid-fit the alternate tire curve against the authored synthetic design targets."""
import csv
import json
import math
import pathlib

ROOT=pathlib.Path(__file__).resolve().parent.parent


def curve(demand, shape, rate):
    return math.sin(shape*math.atan(rate*demand))


def mse(points, shape, rate):
    return sum((curve(d,shape,rate)-y)**2 for d,y in points)/len(points)


def main():
    samples={"fit":[],"holdout":[]}
    with (ROOT/"assets"/"reference"/"tire-synthetic.csv").open() as stream:
        for row in csv.DictReader(stream):
            samples[row["split"]].append((float(row["demand"]),float(row["normalized_force"])))
    error,shape,rate=min((mse(samples["fit"],s/100,r/100),s/100,r/100)
                        for s in range(115,171) for r in range(75,161))
    brush_rmse=math.sqrt(sum(((1-(1-min(1,d/3))**3)-y)**2 for d,y in samples["holdout"])/len(samples["holdout"]))
    print(json.dumps({"source":"authored synthetic force targets","fit":len(samples["fit"]),"holdout":len(samples["holdout"]),
                      "shape":shape,"rate":rate,"fit_rmse":math.sqrt(error),
                      "holdout_rmse":math.sqrt(mse(samples["holdout"],shape,rate)),
                      "brush_holdout_rmse":brush_rmse}))
    header=(ROOT/"include"/"apex"/"tire_reference.hpp").read_text()
    if f"fitted_shape = {shape:.2f}" not in header or f"fitted_rate = {rate:.2f}" not in header:
        raise SystemExit("frozen fitted constants differ from the synthetic fit")


if __name__=="__main__":
    main()
