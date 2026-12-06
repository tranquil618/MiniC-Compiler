int n;
int i = 1;
int sum = 0;
read(n);
while (i <= n) {
    if (i - i / 2 * 2 == 0) {
        sum = sum + i;
    } else {
        sum = sum + 0;
    }
    i = i + 1;
}
write(sum);
