#pragma once
// =====================================================================
//  system/comptr.h — 极简 COM 智能指针（MinGW 下不依赖 ATL / WRL）
// =====================================================================

template <class T>
class ComPtr
{
public:
    ComPtr() = default;
    ComPtr(const ComPtr &) = delete;
    ComPtr &operator=(const ComPtr &) = delete;
    ~ComPtr() { reset(); }

    T *get() const { return p_; }
    T **operator&() { return &p_; }
    T *operator->() const { return p_; }
    operator T *() const { return p_; }
    explicit operator bool() const { return p_ != nullptr; }

    void reset()
    {
        if (p_) { p_->Release(); p_ = nullptr; }
    }

private:
    T *p_ = nullptr;
};
