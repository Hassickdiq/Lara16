import os

def yamala(kaynak_dosya, hedef_dosya, sektor_no):
    ofset = sektor_no * 512
    try:
        if not os.path.exists(kaynak_dosya):
            print(f"[HATA] Kaynak dosya bulunamadı: {kaynak_dosya}")
            return

        # Hedef dosya yoksa sıfırdan oluştur
        if not os.path.exists(hedef_dosya):
            with open(hedef_dosya, "wb") as f:
                f.write(b'\x00' * (8 * 512)) # En az 8 sektörlük boş disk oluştur

        with open(hedef_dosya, "r+b") as f_hedef:
            f_hedef.seek(ofset)
            with open(kaynak_dosya, "rb") as f_kaynak:
                veri = f_kaynak.read()
                f_hedef.write(veri)
                print(f"[BASARILI] {kaynak_dosya} ({len(veri)} bayt) -> {hedef_dosya} [Sektör {sektor_no} -> Ofset: 0x{ofset:X}]")
    
    except Exception as e:
        print(f"[HATA] Bir hata oluştu: {e}")

# Eski A.img varsa silip temiz bir imajla başlatalarım (İsteğe bağlı)
if os.path.exists("A.img"):
    os.remove("A.img")

# Sektör yerleşimleri
yamala("boot.bin", "A.img", 0)   # 0. Sektör (0. bayt)
yamala("bdos.bin", "A.img", 2)   # 2. Sektör (1024. bayt)
yamala("ccp.bin", "A.img",  9)   # 6. Sektör (3072. bayt)