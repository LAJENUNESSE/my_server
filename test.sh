path=$1
#列出文件名
files=$(ls $path)

for filename in $files
do
	#将文件名打印至filename.txt
    echo $filename >> filename.txt
done
