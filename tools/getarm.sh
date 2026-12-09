#!/bin/bash
# Install an ARM-capable objdump (binutils-multiarch is smallest reliable option)
export DEBIAN_FRONTEND=noninteractive
echo "=== apt update ==="
apt-get update -qq 2>&1 | tail -2
echo "=== install binutils-multiarch ==="
apt-get install -y -qq binutils-multiarch 2>&1 | tail -3
echo "=== locate multiarch objdump ==="
ls -la /usr/bin/objdump* 2>/dev/null
command -v objdump-multiarch objdump
echo "=== does it know ARM now? ==="
(objdump-multiarch -i 2>/dev/null || objdump -i 2>/dev/null) | grep -i arm | head -3 || echo "still no arm"
