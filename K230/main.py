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
from media.pyaudio import *
import media.wave as wave
from ybUtils.YbSpeaker import YbSpeaker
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
_state = 'IDLE'          # 'IDLE' 或 'ACTIVE'
_ebike_first_seen = 0    # e-bike 首次连续出现的时间戳
_ebike_lost_time = 0     # e-bike 消失的时间戳
_last_uart_send_time = 0
_ENTER_MS = 1500         # e-bike 持续出现多久触发 '1'
_EXIT_MS = 2000          # e-bike 消失多久后发 '0'
_HEARTBEAT_MS = 1000     # ACTIVE 状态下心跳重发间隔


# 自定义YOLO检测类，继承自AIBase基类
class YOLOv12App(AIBase):
    def __init__(self, kmodel_path, model_input_size, anchors, confidence_threshold=0.5, nms_threshold=0.2, rgb888p_size=[224,224], display_size=[1920,1080], debug_mode=0):
        super().__init__(kmodel_path, model_input_size, rgb888p_size, debug_mode)

        self.class_id = ["human", "e-bike"]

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

        # ==================== 多目标平滑追踪器配置 ====================
        self.tracks = []                 # 记录所有追踪的目标列表
        self.require_frames = 3          # 连续检测到几帧才开始显示
        self.max_frames_hold = 8         # 容忍丢失的最大帧数
        self.smooth_alpha = 0.4          # 平滑系数
        self.iou_match_threshold = 0.3   # 帧间匹配交并比阈值
        # ===================================================================

        # 抖动过滤：基于display_size(640x480)的90%面积阈值
        self.jitter_area_ratio = 0.9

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

    def is_jitter_frame(self, dets):
        """检查是否有检测框面积超过display_size的90%，是则认为是抖动帧"""
        screen_area = 640 * 480
        threshold = screen_area * self.jitter_area_ratio
        for det in dets:
            x, y, w, h = det[0], det[1], det[2], det[3]
            # 将坐标从rgb888p_size映射到display_size(640x480)
            dw = w * self.display_size[0] / self.rgb888p_size[0]
            dh = h * self.display_size[1] / self.rgb888p_size[1]
            box_area = dw * dh
            if box_area >= threshold:
                return True
        return False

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

            # 2.5 抖动过滤：NMS后、追踪器前，有超大框则丢弃整帧
            if self.is_jitter_frame(nms_dets):
                return []

            # 3. 多目标 IoU 追踪与平滑
            matched_track_indices = set()
            new_tracks = []

            for det in nms_dets:
                x, y, w, h, cls_id, score = det
                best_iou = 0
                best_track_idx = -1

                for i, track in enumerate(self.tracks):
                    if i in matched_track_indices: continue
                    if track['class_id'] != cls_id: continue
                    iou = self.calculate_iou(track['box'], [x, y, w, h])
                    if iou > best_iou:
                        best_iou = iou
                        best_track_idx = i

                if best_iou >= self.iou_match_threshold:
                    matched_track_indices.add(best_track_idx)
                    track = self.tracks[best_track_idx]
                    track['count'] = min(self.max_frames_hold, track['count'] + 1)
                    track['score'] = score
                    alpha = self.smooth_alpha
                    track['box'] = [
                        track['box'][0] * (1 - alpha) + x * alpha,
                        track['box'][1] * (1 - alpha) + y * alpha,
                        track['box'][2] * (1 - alpha) + w * alpha,
                        track['box'][3] * (1 - alpha) + h * alpha
                    ]
                else:
                    new_tracks.append({
                        'class_id': cls_id,
                        'box': [x, y, w, h],
                        'score': score,
                        'count': 1
                    })

            for i, track in enumerate(self.tracks):
                if i not in matched_track_indices:
                    track['count'] -= 1

            self.tracks = [t for t in self.tracks if t['count'] > 0]
            self.tracks.extend(new_tracks)

            # 4. 生成最终绘制列表
            final_display_res = []
            for t in self.tracks:
                if t['count'] >= self.require_frames:
                    final_display_res.append([t['box'][0], t['box'][1], t['box'][2], t['box'][3], t['class_id'], t['score']])

        return final_display_res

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


class AudioPlayer:
    def __init__(self, wav_path):
        self.wav_path = wav_path
        self.spk = YbSpeaker()

    def play_blocking(self):
        try:
            wf = wave.open(self.wav_path, 'rb')
            sample_width = wf.get_sampwidth()
            if sample_width != 2:
                print("[Audio] ERROR: Only 16-bit WAV supported, got %d-bit" % (sample_width * 8))
                wf.close()
                return
            channels = wf.get_channels()
            framerate = wf.get_framerate()
            CHUNK = int(framerate / 25)

            self.spk.enable()
            p = PyAudio()
            p.initialize(CHUNK)
            stream = p.open(
                format=p.get_format_from_width(sample_width),
                channels=channels,
                rate=framerate,
                output=True,
                frames_per_buffer=CHUNK
            )
            stream.volume(vol=100)

            data = wf.read_frames(CHUNK)
            while data:
                os.exitpoint()
                stream.write(data)
                data = wf.read_frames(CHUNK)

            stream.stop_stream()
            stream.close()
            p.terminate()
            wf.close()
            self.spk.disable()
        except Exception as e:
            print("[Audio] Play failed:", e)


if __name__ == "__main__":
    display_mode = "lcd"
    rgb888p_size = [640, 360]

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

    INPUT_SIZE = [320, 320]

    audio_player = AudioPlayer('/data/audio/e-bike.wav')

    yolo_det = YOLOv12App(kmodel_path, model_input_size=INPUT_SIZE, anchors=anchors,
                          confidence_threshold=confidence_threshold, nms_threshold=nms_threshold,
                          rgb888p_size=rgb888p_size, display_size=display_size, debug_mode=0)
    yolo_det.config_preprocess()

    try:
        frame_count = 0
        while True:
            frame_count += 1
            os.exitpoint()
            with ScopedTiming("total", 1):
                img = pl.get_frame()
                res = yolo_det.run(img)
                yolo_det.draw_result(pl, res)
                pl.show_image()
                if frame_count % 30 == 0:
                    gc.collect()

            now = utime.ticks_ms()
            detected_classes = [yolo_det.class_id[int(d[4])] for d in res]
            ebike_present = "e-bike" in detected_classes

            if _state == 'IDLE':
                if ebike_present:
                    if _ebike_first_seen == 0:
                        _ebike_first_seen = now
                    elif utime.ticks_diff(now, _ebike_first_seen) >= _ENTER_MS:
                        uart.write(b'1')
                        _last_uart_send_time = now
                        _state = 'ACTIVE'
                else:
                    _ebike_first_seen = 0

            elif _state == 'ACTIVE':
                if ebike_present:
                    _ebike_lost_time = 0
                    audio_player.play_blocking()
                    yolo_det.tracks = []
                    for _ in range(6):
                        pl.get_frame()
                    if utime.ticks_diff(now, _last_uart_send_time) >= _HEARTBEAT_MS:
                        uart.write(b'1')
                        _last_uart_send_time = now
                else:
                    if _ebike_lost_time == 0:
                        _ebike_lost_time = now
                    elif utime.ticks_diff(now, _ebike_lost_time) >= _EXIT_MS:
                        uart.write(b'0')
                        _last_uart_send_time = now
                        _state = 'IDLE'
                        _ebike_first_seen = 0
                        _ebike_lost_time = 0

    except Exception as e:
        print(e)
    finally:
        yolo_det.deinit()
        pl.destroy()