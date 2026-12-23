"""Apply the four display changes to the locked Waveshare component."""
import hashlib
from pathlib import Path
path=Path(__file__).resolve().parent/'managed_components/waveshare__esp32_s3_touch_amoled_2_16/esp32_s3_touch_amoled_2_16.c'
def modify(data):
    normalized=data.replace(b'\r\n',b'\n').replace(b'\n',b'\r\n')
    digest=hashlib.sha256(normalized).hexdigest()
    goal='c3e135a9d587ea2467fce89874d7bad410ad7704321ec3caaf90cd40771e57c5'
    if digest==goal:return data
    if digest=="a1fafa9d6bf1cfe6a526d5bdccdc68144aaedf4e60a96c561dae7f3ad2a02287":
        return normalized.replace(b'.buffer_height = 8,',b'.buffer_height = 16,',1).replace(b'.use_psram = true,',b'.use_psram = false,',1)
    if digest!='b75b84c8311839e67fa360216a1bc36ab8b65c877d6c0e74fbf284de0a735be2':
        raise ValueError("Unexpected BSP source. Check dependency version.")
    out=normalized.replace(b'BSP_LCD_H_RES * BSP_LCD_V_RES * BSP_LCD_BITS_PER_PIXEL / 8,',b'BSP_LCD_H_RES * 16 * BSP_LCD_BITS_PER_PIXEL / 8,',1)
    out=out.replace(b'.buffer_height = 50,',b'.buffer_height = 16,',1)
    out=out.replace(b'return esp_lv_adapter_lock(timeout_ms);',b'return esp_lv_adapter_lock(timeout_ms) == ESP_OK;',1)
    out=out.replace(b'.use_psram = true,',b'.use_psram = false,',1)
    if hashlib.sha256(out).hexdigest()!=goal:raise ValueError("BSP mismatch")
    return out
if __name__=='__main__':
    src=path.read_bytes()
    edited=modify(src)
    if src!=edited:path.write_bytes(edited)
    print("Waveshare display settings checked.")
