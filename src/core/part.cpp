// A piece of the state. Copies share it: Edit() makes a private copy the first time after a publish, so a reader keeps
// what it has, and publishing costs one pointer for a piece that didn't change.
template <typename T>
class Part {
   public:
    Part() = default;
    Part(const Part& other) : p_(other.p_), own_(false) {}
    Part& operator=(const Part& other) {
        p_ = other.p_;
        own_ = false;
        return *this;
    }
    const T& operator*() const { return *p_; }
    const T* operator->() const { return p_.get(); }

    // The rest is for the owner, on the window thread.
    T& Edit() {
        if (!own_ || p_.use_count() > 1) p_ = std::make_shared<T>(*p_);
        own_ = true;
        return *p_;
    }
    void Set(T value) {
        p_ = std::make_shared<T>(std::move(value));
        own_ = true;
    }
    void Seal() { own_ = false; }   // on publish: the next Edit() copies again

   private:
    std::shared_ptr<T> p_ = std::make_shared<T>();
    bool own_ = true;
};
