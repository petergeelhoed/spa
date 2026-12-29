:
a=$(date +%s --date 2020-01-01)
b=$(date +%s --date 2027-01-01)
for i in $(seq $a 86400 $b )
do
    echo $i 
done | build/noon | sed 1d

