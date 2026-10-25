int f(int x) {
    if (x <= 1) return x;
    return f(x-1) + f(x-2);
}

int main() {
    int fib = f(10);
    return 0;
}