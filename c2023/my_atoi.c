#include <ctype.h> // 为 isdigit 函数包含此头文件
#include <limits.h> // 为 INT_MAX 和 INT_MIN 包含此头文件
#include <stdio.h>


int my_atoi(const char *str) {
    int res = 0; // 最终结果
    int sign = 1; // 符号，1 表示正数，-1 表示负数
    const char *s = str; // 指针用于遍历字符串

    // 跳过前导空白字符
    while (isspace((unsigned char)*s)) s++;

    // 检查符号
    if (*s == '+' || *s == '-') {
        sign = (*s == '-') ? -1 : 1;
        s++;
    }

    // 转换数字
    while (*s) {
        if (isdigit((unsigned char)*s)) {
            // 确保不会溢出
            if (res > INT_MAX / 10 || (res == INT_MAX / 10 && *s - '0' > INT_MAX % 10)) {
                // 根据需要设置为 INT_MAX 或 INT_MIN
                if (sign == 1) return INT_MAX;
                else return INT_MIN;
            }
            res = res * 10 + (*s - '0');
            s++;
        } else {
            // 遇到非数字字符，停止解析
            break;
        }
    }

    return sign * res;
}

int main(int argc, char const *argv[])
{
    char* str1 = "12345";
    char* str2 = "-6789";
    char* str3 = "123a45";
    char* str4 = "abc123";
    char* str5 = "12345678901234567890";
    char* str6 = "-12345678901234567890";
    int res1 = my_atoi(str1);
    int res2 = my_atoi(str2);
    int res3 = my_atoi(str3);
    int res4 = my_atoi(str4);
    int res5 = my_atoi(str5);
    int res6 = my_atoi(str6);
    printf("res1: %d\n", res1);
    printf("res2: %d\n", res2);
    printf("res3: %d\n", res3);
    printf("res4: %d\n", res4);
    printf("res5: %d\n", res5);
    printf("res6: %d\n", res6);
    return 0;
}
