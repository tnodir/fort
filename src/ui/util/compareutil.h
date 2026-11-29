#ifndef COMPAREUTIL_H
#define COMPAREUTIL_H

class CompareUtil
{
public:
    template<typename T>
    static int compareValues(const T &a, const T &b)
    {
        if (a < b)
            return -1;

        return (b < a) ? 1 : 0;
    }
};

#endif // COMPAREUTIL_H
