"""Fixed Step 2A model; CPU reference, not embedded inference."""
import torch
from torch import nn


class CryCNN(nn.Module):
    def __init__(self):
        super().__init__()
        layers = []
        for source, dest in ((1, 8), (8, 16), (16, 24), (24, 32)):
            layers += [nn.Conv2d(source, dest, 3, stride=2, padding=1), nn.ReLU()]
        self.features = nn.Sequential(*layers)
        self.dropout = nn.Dropout(0.2)
        self.output = nn.Linear(32, 1)

    def forward(self, inputs):
        if inputs.ndim != 4 or tuple(inputs.shape[1:]) != (1, 40, 97):
            raise ValueError("Expected N x 1 x 40 x 97")
        return self.output(self.dropout(self.features(inputs).mean(dim=(2, 3)))).squeeze(1)


def seed_everything(seed, threads=2):
    import random
    import numpy as np
    random.seed(seed)
    np.random.seed(seed)
    torch.manual_seed(seed)
    torch.set_num_threads(threads)
    torch.use_deterministic_algorithms(True)
