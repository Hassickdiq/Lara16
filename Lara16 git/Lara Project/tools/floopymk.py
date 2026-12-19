#!/usr/bin/env python3
import sys
import os
import struct
import random
import datetime
import argparse

SECTOR_SIZE = 512
TOTAL_SECTORS = 2880
DISK_SIZE = TOTAL_SECTORS * SECTOR_SIZE  # 1,474,560 Bayt

BITMAP_LBA = 5
BITMAP_SIZE = 512                        # Tam 1 sektör (4096 bit, 2880 sektör için)

DIR_START_LBA = 6
DIR_SECTOR_COUNT = 4
MAX_DIR_ENTRIES = (DIR_SECTOR_COUNT * SECTOR_SIZE) // 32  # 64 giriş
DATA_START_LBA = DIR_START_LBA + DIR_SECTOR_COUNT         # LBA 10

MAX_PACKETS_PER_FILE = 8
PTRS_PER_PACKET = 256
MAX_FILE_SIZE = MAX_PACKETS_PER_FILE * PTRS_PER_PACKET * SECTOR_SIZE  # 1 MB

# Dizin Giriş Durum/Tür Baytları (Offset 0)
ENTRY_FILE   = 0x00  # Normal aktif dosya
ENTRY_DIR    = 0x20  # Klasör (Directory)
ENTRY_EMPTY  = 0xE5  # Boş veya silinmiş giriş


def set_bitmap_bit(bitmap, lba, used=True):
    """Belirtilen LBA sektörünü bitmap içinde 1 (dolu) veya 0 (boş) olarak işaretler."""
    if lba < 0 or lba >= TOTAL_SECTORS:
        return
    byte_index = lba // 8
    bit_offset = lba % 8
    if used:
        bitmap[byte_index] |= (1 << bit_offset)
    else:
        bitmap[byte_index] &= ~(1 << bit_offset)


def get_fat_date(filepath=None):
    """Dosyanın değiştirilme tarihini (veya bugünü) 16-bit FAT tarih formatına çevirir."""
    if filepath and os.path.exists(filepath):
        dt = datetime.datetime.fromtimestamp(os.path.getmtime(filepath))
    else:
        dt = datetime.datetime.now()
    
    year = max(0, min(127, dt.year - 1980))
    month = max(1, min(12, dt.month))
    day = max(1, min(31, dt.day))
    
    return (year << 9) | (month << 5) | day


def format_bfs_name(filepath):
    """Dosya yolunu BFS144 8.3 (BÜYÜK HARF) formatına çevirir."""
    basename = os.path.basename(filepath)
    name, ext = os.path.splitext(basename)
    ext = ext.lstrip('.')
    
    clean_name = name.upper().encode("ascii", "ignore").decode("ascii")[:8]
    clean_ext = ext.upper().encode("ascii", "ignore").decode("ascii")[:3]
    
    return clean_name, clean_ext


def write_bpb_header(disk, volume_label="BFS144"):
    """
    Sektör 0 içine BFS144 BPB (Disk Parametreleri) tablosunu Big-Endian olarak yazar.
    Lara16 Big-Endian çalıştığı için tüm çok-baytlı tamsayılar Big-Endian (>H, >I) paketlenir.
    """
    if disk[0:3] == b'\x00\x00\x00':
        disk[0:3] = b'\xEB\x3C\x90'
    
    disk[3:11] = b"BFS144  "                              # Offset 3 (8B): Dosya sistemi imzası
    struct.pack_into(">H", disk, 11, SECTOR_SIZE)         # Offset 11 (2B): Sektör boyutu (512)
    struct.pack_into(">B", disk, 13, 1)                   # Offset 13 (1B): Sektör/cluster (1)
    struct.pack_into(">H", disk, 14, 5)                   # Offset 14 (2B): Rezerv sektör sayısı (0-4)
    struct.pack_into(">B", disk, 16, 1)                   # Offset 16 (1B): Bitmap sektör sayısı (1)
    struct.pack_into(">H", disk, 17, DIR_SECTOR_COUNT)    # Offset 17 (2B): Kök dizin sektör sayısı (4)
    struct.pack_into(">H", disk, 19, DIR_START_LBA)       # Offset 19 (2B): Kök dizin başlangıç LBA (6)
    struct.pack_into(">H", disk, 21, DATA_START_LBA)      # Offset 21 (2B): Veri alanı başlangıç LBA (10)
    struct.pack_into(">H", disk, 23, TOTAL_SECTORS)       # Offset 23 (2B): Toplam sektör (2880)
    struct.pack_into(">I", disk, 25, 0)                   # Offset 25 (4B): Rezerv
    struct.pack_into(">I", disk, 29, random.getrandbits(32))  # Offset 29 (4B): Volume ID
    
    clean_label = volume_label.upper().encode("ascii", "ignore").decode("ascii")[:11].ljust(11)
    disk[33:44] = clean_label.encode("ascii")             # Offset 33 (11B): Volume Label
    
    struct.pack_into(">H", disk, 44, 128)                 # Offset 44 (2B): Maks. giriş/klasör (128)
    struct.pack_into(">H", disk, 46, MAX_PACKETS_PER_FILE)# Offset 46 (2B): Maks. paket/dosya (8)
    struct.pack_into(">H", disk, 48, PTRS_PER_PACKET)     # Offset 48 (2B): Paket başına pointer (256)
    
    # Boot imzası (0xAA55 -> Big-Endian: AA 55)
    struct.pack_into(">H", disk, 510, 0xAA55)


def create_image(filename, volume_label="BFS144", boot_bin=None, ccp_bin=None, external_files=None, raw_files=None):
    disk = bytearray(DISK_SIZE)
    bitmap = bytearray(BITMAP_SIZE)

    # 1. Meta sektörleri (LBA 0..9: Boot, CCP, Bitmap, Kök Dizin) bitmap'te dolu işaretle
    for s in range(DATA_START_LBA):
        set_bitmap_bit(bitmap, s, True)

    # 2. Kök dizin alanını 0xE5 (boş/silinmiş) ile doldur
    dir_start = DIR_START_LBA * SECTOR_SIZE
    dir_end = dir_start + (DIR_SECTOR_COUNT * SECTOR_SIZE)
    disk[dir_start:dir_end] = bytes([ENTRY_EMPTY]) * (DIR_SECTOR_COUNT * SECTOR_SIZE)

    # 3. boot.bin varsa LBA 0'a yaz (Max 1 sektör)
    if boot_bin and os.path.exists(boot_bin):
        with open(boot_bin, "rb") as f:
            data = f.read()[:SECTOR_SIZE]
            disk[0:len(data)] = data
            print(f"[BOOT] {boot_bin} -> LBA 0 ({len(data)} bayt)")

    # BPB başlığını ve Volume Label'ı Sektör 0'a işle
    write_bpb_header(disk, volume_label)

    # 4. ccp.bin varsa LBA 1..4 arasına yaz (Max 4 sektör = 2048 bayt)
    if ccp_bin and os.path.exists(ccp_bin):
        max_ccp_size = (BITMAP_LBA - 1) * SECTOR_SIZE
        with open(ccp_bin, "rb") as f:
            data = f.read()[:max_ccp_size]
            disk[1 * SECTOR_SIZE : 1 * SECTOR_SIZE + len(data)] = data
            print(f"[CCP]  {ccp_bin} -> LBA 1..4 ({len(data)} bayt)")

    # 5. Eklenecek dosyaları topla: (NAME, EXT, byte_content, fat_date)
    files_to_write = []
    
    if raw_files:
        for name, ext, content in raw_files:
            files_to_write.append((name, ext, content, get_fat_date()))

    if external_files:
        for filepath in external_files:
            if not os.path.exists(filepath):
                print(f"[UYARI] Dosya bulunamadi, atlaniyor: {filepath}")
                continue
            name, ext = format_bfs_name(filepath)
            with open(filepath, "rb") as f:
                content = f.read()
            files_to_write.append((name, ext, content, get_fat_date(filepath)))

    # 6. Dosyaları Paket Sektörleri + Veri Sektörleri olarak diske yerleştir
    current_lba = DATA_START_LBA
    for idx, (name, ext, content, fat_date) in enumerate(files_to_write):
        if idx >= MAX_DIR_ENTRIES:
            print("[UYARI] Maksimum kök dizin kapasitesine (64 dosya) ulasildi!")
            break

        file_size = len(content)
        if file_size > MAX_FILE_SIZE:
            print(f"[HATA] {name}.{ext} 1 MB sinirini asiyor ({file_size} bayt), atlaniyor!")
            continue

        data_sectors_count = (file_size + SECTOR_SIZE - 1) // SECTOR_SIZE if file_size > 0 else 0
        packet_sectors_count = (data_sectors_count + PTRS_PER_PACKET - 1) // PTRS_PER_PACKET if data_sectors_count > 0 else 1
        total_needed_sectors = packet_sectors_count + data_sectors_count

        if current_lba + total_needed_sectors > TOTAL_SECTORS:
            print(f"[HATA] Disk dolu! {name}.{ext} yazilamadi.")
            break

        if file_size == 0:
            last_sector_bytes = 0
        else:
            rem = file_size % SECTOR_SIZE
            last_sector_bytes = SECTOR_SIZE if rem == 0 else rem

        # Paket sektörlerini tahsis et (Boş pointer'lar 0xFFFF)
        packet_lbas = []
        for _ in range(packet_sectors_count):
            pkt_lba = current_lba
            current_lba += 1
            set_bitmap_bit(bitmap, pkt_lba, True)
            packet_lbas.append(pkt_lba)
            pkt_offset = pkt_lba * SECTOR_SIZE
            disk[pkt_offset : pkt_offset + SECTOR_SIZE] = b'\xFF' * SECTOR_SIZE

        # Veri sektörlerini tahsis et ve paket sektörüne Big-Endian pointer kaydet
        for s in range(data_sectors_count):
            data_lba = current_lba
            current_lba += 1
            set_bitmap_bit(bitmap, data_lba, True)

            chunk = content[s * SECTOR_SIZE : (s + 1) * SECTOR_SIZE]
            padded_chunk = chunk.ljust(SECTOR_SIZE, b'\x00')
            
            d_offset = data_lba * SECTOR_SIZE
            disk[d_offset : d_offset + SECTOR_SIZE] = padded_chunk

            # Paket sektörü pointer'ı: Big-Endian (>H)
            pkt_idx = s // PTRS_PER_PACKET
            ptr_idx = s % PTRS_PER_PACKET
            pkt_offset = (packet_lbas[pkt_idx] * SECTOR_SIZE) + (ptr_idx * 2)
            struct.pack_into(">H", disk, pkt_offset, data_lba)

        # 32 Baytlık BFS144 Dizin Girişini Big-Endian Olarak Oluştur
        entry = bytearray(32)
        entry[0] = ENTRY_FILE                                     # 0x00 = Normal dosya (Klasör: 0x20, Boş: 0xE5)
        entry[1:9] = name.upper().ljust(8).encode("ascii")[:8]    # 8 bayt isim
        entry[9:12] = ext.upper().ljust(3).encode("ascii")[:3]    # 3 bayt uzantı
        
        # Big-Endian (>HH): son_sektor_bayt ve FAT Tarih
        struct.pack_into(">HH", entry, 12, last_sector_bytes, fat_date)

        # Big-Endian (>H): ptr[8] Paket LBA'ları
        for p in range(MAX_PACKETS_PER_FILE):
            ptr_val = packet_lbas[p] if p < len(packet_lbas) else 0xFFFF
            struct.pack_into(">H", entry, 16 + (p * 2), ptr_val)

        e_offset = dir_start + (idx * 32)
        disk[e_offset : e_offset + 32] = entry

        print(
            f"[FILE] {name.ljust(8)}.{ext.ljust(3)} -> "
            f"Paket LBA: {packet_lbas[0]:<4} | "
            f"{data_sectors_count} veri sek. | "
            f"Boyut: {file_size} B (Son sek: {last_sector_bytes} B)"
        )

    # 7. Bitmap'i 5. sektöre (LBA 5) yaz
    bitmap_offset = BITMAP_LBA * SECTOR_SIZE
    disk[bitmap_offset : bitmap_offset + BITMAP_SIZE] = bitmap
    used_data_sectors = current_lba - DATA_START_LBA
    print(f"[BMAP] LBA {BITMAP_LBA} -> {BITMAP_SIZE} bayt bitmap yazildi ({used_data_sectors}/2870 veri sektoru dolu)")

    with open(filename, "wb") as f:
        f.write(disk)
    print(f"[OK] '{filename}' [Etiket: {volume_label.upper()[:11]}] (Big-Endian) olusturuldu ({len(disk):,} bayt).")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="BFS144 Big-Endian Disk Imaji Olusturucu")
    parser.add_argument("image", nargs="?", help="Olusturulacak disk imaj dosyasi (Orn: disk.img)")
    parser.add_argument("-o", "--output", help="Cikti imaj dosyasi (Alternatif bayrak)")
    parser.add_argument("-l", "--label", default=None, help="Disk Volume Label / Etiketi (Maks 11 karakter)")
    parser.add_argument("-b", "--boot", help="Bootloader binary dosyasi (LBA 0)")
    parser.add_argument("-c", "--ccp", help="CCP/Kernel sistem dosyasi (LBA 1-4)")
    parser.add_argument("-f", "--files", nargs="*", default=[], help="Imaja eklenecek dis dosyalar")
    parser.add_argument("extra_files", nargs="*", help="Imaja eklenecek dis dosyalar")
    
    args = parser.parse_args()

    output_img = args.output or args.image
    if not output_img:
        parser.error("Lutfen olusturulacak disk imaj adini belirtin! Ornek: python floopymk.py sistem.img")

    all_files = list(args.files) + list(args.extra_files)

    if args.label:
        vol_label = args.label
    else:
        base_label = os.path.splitext(os.path.basename(output_img))[0]
        vol_label = base_label.upper()[:11] if base_label else "BFS144"

    default_raw = []
    if not all_files:
        default_raw = [
            ("HELLO", "TXT", b"Lara OS BFS144 dosya sistemi calisiyor!\r\n"),
        ]

    create_image(
        filename=output_img,
        volume_label=vol_label,
        boot_bin=args.boot,
        ccp_bin=args.ccp,
        external_files=all_files,
        raw_files=default_raw
    )