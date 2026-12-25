G=/config/usb_gadget/g1; F=$G/functions/mass_storage.0
echo "" > $G/UDC; sleep 1
mkdir -p $F/lun.1
for l in 0 1; do echo 0 > $F/lun.$l/cdrom; echo 0 > $F/lun.$l/ro; echo 0 > $F/lun.$l/removable; done
echo /dev/block/sda38 > $F/lun.0/file
echo /dev/block/sda37 > $F/lun.1/file
[ -e $G/configs/b.1/f2 ] || ln -s $F $G/configs/b.1/f2
echo a600000.usb > $G/UDC
