"""Recreate the local 21-class segmentation graph with CPU Torch 2.5.1, torchvision 0.20.1 and ONNX 1.17."""
import sys
import torch
from torchvision.models.segmentation import lraspp_mobilenet_v3_large, LRASPP_MobileNet_V3_Large_Weights


class Segment(torch.nn.Module):
    def __init__(self):
        super().__init__()
        self.network = lraspp_mobilenet_v3_large(weights=LRASPP_MobileNet_V3_Large_Weights.COCO_WITH_VOC_LABELS_V1)

    def forward(self, image):
        return self.network(image)['out'].argmax(1).to(torch.uint8)


if __name__ == '__main__':
    torch.set_num_threads(2)
    torch.onnx.export(Segment().eval(), torch.zeros(1, 3, 384, 384), sys.argv[1],
                      input_names=['pixel_values'], output_names=['classes'], opset_version=17)
