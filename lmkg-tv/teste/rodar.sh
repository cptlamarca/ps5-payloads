# uso: rodar.sh <segundos> <roteiro>
R=$(cd "$(dirname "$0")/.." && pwd)
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=${AUD:-dummy} LMKGTV_TESTE=1 LMKGTV_APP="$R" LMKGTV_DADOS=${DADOS:-/tmp/lt} LMKGTV_FOTOS=/tmp/fotos LMKGTV_ROTEIRO="$2"
mkdir -p /tmp/fotos; find /tmp/fotos -name '*.bmp' -delete; timeout $1 "$R/build/lmkg-tv-pc"; echo "saiu $?"
