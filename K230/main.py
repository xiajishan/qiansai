from libs.PipeLine import PipeLine, ScopedTiming
from libs.AIBase import AIBase
from libs.AI2D import Ai2d
import os, sys, gc, time, random, utime
import ujson
from media.media import *
from time import *
import nncase_runtime as nn
import ulab.numpy as np
import image
import aidemo
from machine import UART

# ========================== 串口初始化及调试信息 ==========================
# 初始化 UART1: TX=GPIO9, RX=GPIO10, 波特率115200
uart = UART(1, baudrate=115200, tx=9, rx=10)

# --- 开机发送调试信息，用于验证串口硬件连通性 ---
try:
    # 发送字符串信息，末尾添加回车换行便于串口助手阅读
    uart.write("YOLOv12 UART Init OK. Baudrate=115200. TX=9, RX=10\r\n")
    print("[UART] Debug message sent.")
except Exception as e:
    print("[UART] Failed to send debug message:", e)
# =========================================================================

# UART 状态机
_UART_STATE_IDLE = 0         # 无危险品/仅person, 每3秒发0心跳
_UART_STATE_DETECTING = 1    # 检测到危险品, 等2秒确认
_UART_STATE_ALERT = 2        # 危险品确认, 每1秒重发
_UART_STATE_CLEARING = 3     # 危险品消失, 等1秒确认

_uart_state = _UART_STATE_IDLE       # 当前状态
_uart_state_entry_time = 0           # 进入当前状态的时间戳 (ticks_ms)
_uart_last_send_time = 0             # 上次发送时间戳
_uart_current_class = None           # 当前跟踪的危险品类别

# 类别 → UART 发送字符映射 (person 不发送)
_CLASS_UART_MAP = {
    "e-bike": b'1',
    "flame": b'2',
    "dianchi": b'3',
    "gas-cylinder": b'4',
    "cigarette": b'5',
    "smoking": b'5',
}


# 自定义YOLO检测类，继承自AIBase基类
class YOLOv12App(AIBase):
    def __init__(self, kmodel_path, model_input_size, anchors, confidence_threshold=0.5, nms_threshold=0.2, rgb888p_size=[224,224], display_size=[1920,1080], debug_mode=0):
        super().__init__(kmodel_path, model_input_size, rgb888p_size, debug_mode)

        self.class_id = ["smoking", "dianchi", "e-bike", "flame", "gas-cylinder", "person", "cigarette"]

        self.kmodel_path = kmodel_path
        self.model_input_size = model_input_size
        self.confidence_threshold = confidence_threshold
        self.nms_threshold = nms_threshold
        self.anchors = anchors
        self.rgb888p_size = [ALIGN_UP(rgb888p_size[0], 16), rgb888p_size[1]]
        self.display_size = [ALIGN_UP(display_size[0], 16), display_size[1]]
        self.debug_mode = debug_mode
        self.ai2d = Ai2d(debug_mode)
        self.ai2d.set_ai2d_dtype(nn.ai2d_format.NCHW_FMT, nn.ai2d_format.NCHW_FMT, np.uint8, np.uint8)


    def config_preprocess(self, input_image_size=None):
        with ScopedTiming("set preprocess config", self.debug_mode > 0):
            ai2d_input_size = input_image_size if input_image_size else self.rgb888p_size
            top, bottom, left, right = self.get_padding_param()
            self.ai2d.pad([0, 0, 0, 0, top, bottom, left, right], 0, [104, 117, 123])
            self.ai2d.resize(nn.interp_method.tf_bilinear, nn.interp_mode.half_pixel)
            self.ai2d.build([1,3,ai2d_input_size[1],ai2d_input_size[0]],[1,3,self.model_input_size[1],self.model_input_size[0]])

    # 计算两个框的交并比 (IoU)
    def calculate_iou(self, box1, box2):
        # box格式: [cx, cy, w, h]
        b1_x1, b1_y1 = box1[0] - box1[2]/2, box1[1] - box1[3]/2
        b1_x2, b1_y2 = box1[0] + box1[2]/2, box1[1] + box1[3]/2
        b2_x1, b2_y1 = box2[0] - box2[2]/2, box2[1] - box2[3]/2
        b2_x2, b2_y2 = box2[0] + box2[2]/2, box2[1] + box2[3]/2

        inter_x1 = max(b1_x1, b2_x1)
        inter_y1 = max(b1_y1, b2_y1)
        inter_x2 = min(b1_x2, b2_x2)
        inter_y2 = min(b1_y2, b2_y2)

        inter_area = max(0, inter_x2 - inter_x1) * max(0, inter_y2 - inter_y1)
        b1_area = (b1_x2 - b1_x1) * (b1_y2 - b1_y1)
        b2_area = (b2_x2 - b2_x1) * (b2_y2 - b2_y1)

        union_area = b1_area + b2_area - inter_area
        if union_area == 0:
            return 0
        return inter_area / union_area

    def postprocess(self, results):
        raw_dets = []
        with ScopedTiming("postprocess", self.debug_mode > 0):
            output = results[0]
            if len(output.shape) == 4:
                output = output[0][0]
            elif len(output.shape) == 3:
                output = output[0]

            num_anchors = output.shape[1]

            # 1. 提取所有满足置信度的框
            for i in range(num_anchors):
                result = output[:, i]
                scores = result[4:]

                max_score = np.max(scores)
                if max_score > self.confidence_threshold:
                    class_idx = np.argmax(scores)
                    x = result[0] * max(self.rgb888p_size) / max(self.model_input_size)
                    y = result[1] * max(self.rgb888p_size) / max(self.model_input_size)
                    w = result[2] * max(self.rgb888p_size) / max(self.model_input_size)
                    h = result[3] * max(self.rgb888p_size) / max(self.model_input_size)
                    raw_dets.append([x, y, w, h, class_idx, max_score])

            # 2. NMS (非极大值抑制)
            raw_dets.sort(key=lambda x: x[-1], reverse=True)
            nms_dets = []
            while raw_dets:
                best_box = raw_dets.pop(0)
                nms_dets.append(best_box)
                raw_dets = [box for box in raw_dets if box[4] != best_box[4] or self.calculate_iou(best_box, box) < self.nms_threshold]

        return nms_dets

    def draw_result(self, pl, dets):
        with ScopedTiming("display_draw", self.debug_mode > 0):
            if dets:
                pl.osd_img.clear()
                for det in dets:
                    x, y, w, h = map(lambda x: int(round(x, 0)), det[:4])
                    x = x * self.display_size[0] // self.rgb888p_size[0]
                    y = y * self.display_size[1] // self.rgb888p_size[1]
                    w = w * self.display_size[0] // self.rgb888p_size[0]
                    h = h * self.display_size[1] // self.rgb888p_size[1]

                    pl.osd_img.draw_rectangle(x - w//2, y - h // 2, w, h, color=(255, 0, 255, 0), thickness=2)
                    pl.osd_img.draw_string_advanced(x - w//2, y - h // 2 - 20, 30, "{} {:.2f}".format(self.class_id[det[-2]], det[-1]), color=(255, 0, 255, 0))
            else:
                pl.osd_img.clear()

    def get_padding_param(self):
        dst_w = self.model_input_size[0]
        dst_h = self.model_input_size[1]
        ratio_w = dst_w / self.rgb888p_size[0]
        ratio_h = dst_h / self.rgb888p_size[1]
        ratio = min(ratio_w, ratio_h)
        new_w = int(ratio * self.rgb888p_size[0])
        new_h = int(ratio * self.rgb888p_size[1])
        dw = (dst_w - new_w) / 2
        dh = (dst_h - new_h) / 2
        top = int(round(0))
        bottom = int(round(dh * 2 + 0.1))
        left = int(round(0))
        right = int(round(dw * 2 - 0.1))
        return top, bottom, left, right


if __name__ == "__main__":
    display_mode = "lcd"
    rgb888p_size = [1920, 1080]

    if display_mode == "hdmi":
        display_size = [1920, 1080]
    else:
        display_size = [640, 480]

    kmodel_path = "/sdcard/best.kmodel"
    confidence_threshold = 0.5
    nms_threshold = 0.45
    anchors = None

    pl = PipeLine(rgb888p_size=rgb888p_size, display_size=display_size, display_mode=display_mode)
    pl.create()

    INPUT_SIZE = [640, 640]

    yolo_det = YOLOv12App(kmodel_path, model_input_size=INPUT_SIZE, anchors=anchors,
                          confidence_threshold=confidence_threshold, nms_threshold=nms_threshold,
                          rgb888p_size=rgb888p_size, display_size=display_size, debug_mode=0)
    yolo_det.config_preprocess()

    try:
        while True:
            os.exitpoint()
            with ScopedTiming("total", 1):
                img = pl.get_frame()
                res = yolo_det.run(img)
                yolo_det.draw_result(pl, res)
                pl.show_image()
                gc.collect()

            # 串口状态机
            now = utime.ticks_ms()
            candidates = [d for d in res if yolo_det.class_id[int(d[4])] != "person"] if res else []
            has_danger = len(candidates) > 0
            if has_danger:
                candidates.sort(key=lambda d: d[-1], reverse=True)
                best_cls = yolo_det.class_id[int(candidates[0][4])]
            else:
                best_cls = None

            if _uart_state == _UART_STATE_IDLE:
                if has_danger and best_cls in _CLASS_UART_MAP:
                    _uart_state = _UART_STATE_DETECTING
                    _uart_state_entry_time = now
                    _uart_current_class = best_cls
                else:
                    if utime.ticks_diff(now, _uart_last_send_time) >= 3000:
                        uart.write(b'0')
                        _uart_last_send_time = now

            elif _uart_state == _UART_STATE_DETECTING:
                if has_danger and best_cls == _uart_current_class:
                    if utime.ticks_diff(now, _uart_state_entry_time) >= 2000:
                        _uart_state = _UART_STATE_ALERT
                        _uart_state_entry_time = now
                        uart.write(_CLASS_UART_MAP[_uart_current_class])
                        _uart_last_send_time = now
                else:
                    _uart_state = _UART_STATE_IDLE
                    _uart_current_class = None

            elif _uart_state == _UART_STATE_ALERT:
                if has_danger and best_cls == _uart_current_class:
                    if utime.ticks_diff(now, _uart_last_send_time) >= 1000:
                        uart.write(_CLASS_UART_MAP[_uart_current_class])
                        _uart_last_send_time = now
                else:
                    _uart_state = _UART_STATE_CLEARING
                    _uart_state_entry_time = now

            elif _uart_state == _UART_STATE_CLEARING:
                if has_danger and best_cls == _uart_current_class:
                    _uart_state = _UART_STATE_ALERT
                elif utime.ticks_diff(now, _uart_state_entry_time) >= 1000:
                    uart.write(b'0')
                    _uart_last_send_time = now
                    _uart_state = _UART_STATE_IDLE
                    _uart_current_class = None

    except Exception as e:
        print(e)
    finally:
        yolo_det.deinit()
        pl.destroy()