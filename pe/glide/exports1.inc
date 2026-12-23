// The functions that only glide.dll has. Its other names are those of Glide 2, since more of them do no harm.

// Without a window. The picture lies over the one that the program has in front.
API(int) grSstOpen(int resolution,int refresh,int colors,int origin,int,int buffers) { return grSstWinOpen(0,resolution,refresh,colors,origin,buffers,1); }
API(void) grSstPassthruMode(int mode) { Glide::visible(glide.window,mode!=0); }

// Pointers into the frame buffer count between grLfbBegin and grLfbEnd. Programs can ask for them once and use them for
// every picture, so they stay the same, and what they showed last is brought up to date with every begin.
static struct {
    bool open=false, given[2]={}; // For reading and for writing
    int buffer[2]={BUFFER_BACK,BUFFER_BACK}, mode=LFB_565, origin=ORIGIN_UPPER;
    bool bypass=false;
} direct;
static void *directLock(int write) {
    if (!glide.device) return nullptr;
    auto &l=glide.locks[write];
    l.bits.reserve(size_t(glide.width<=1024 ? 1024 : 2048)*glide.height); // Enough for every format, so that it never moves
    GrLfbInfo info{int(sizeof(GrLfbInfo)),nullptr,0,0,0};
    const bool ok=glide.lock(write,direct.buffer[write],direct.mode,direct.origin,!direct.bypass,&info);
    return ok ? info.bits : nullptr;
}
static void directUnlock(int write) { if (glide.locks[write].on) glide.unlock(write,direct.buffer[write]); }
// Brings out what was written, does something, and lets the program go on writing.
template<class F> static void directChange(F f) {
    const bool on=glide.locks[1].on;
    if (on) directUnlock(1);
    f();
    if (on) directLock(1);
}
API(void) grLfbBegin() {
    if (direct.open || !glide.device) return;
    direct.open=true;
    for (int i=0;i<2;i++) if (direct.given[i] && glide.locks[i].bits.capacity()) directLock(i);
}
API(void) grLfbEnd() {
    if (!direct.open) return;
    directUnlock(1);
    directUnlock(0);
    direct.open=false;
}
static void *directPointer(int write,int buffer) {
    void *p=nullptr;
    const auto change=[&] {
        directUnlock(write);
        direct.buffer[write]=buffer;
        direct.given[write]=true;
        p=directLock(write);
    };
    if (write) change();
    else directChange(change); // What was written shows up in what is read.
    // Outside of a begin only the place counts.
    if (!direct.open) directUnlock(write);
    return p;
}
API(const uint32_t *) grLfbGetReadPtr(int buffer) { return static_cast<const uint32_t *>(directPointer(0,buffer)); }
API(void *) grLfbGetWritePtr(int buffer) { return directPointer(1,buffer); }
// A change of these counts for what is written from now on.
API(void) grLfbWriteMode(int mode) { directChange([&] { direct.mode=mode; }); }
API(void) grLfbBypassMode(int on) { directChange([&] { direct.bypass=on!=0; }); }
API(void) grLfbOrigin(int origin) { directChange([&] { direct.origin=origin; }); }
// These two follow the origin for drawing, and the buffers that the pointers were for.
API(void) guFbReadRegion(int x,int y,int w,int h,void *to,int stride) {
    if (!to || w<=0 || h<=0) return;
    directChange([&] {
        const bool up=glide.state.lowerLeft;
        std::vector<uint16_t> part(size_t(w)*h);
        if (!glide.readRegion(direct.buffer[0],x,up ? glide.height-y-h : y,w,h,w*2,part.data())) return;
        for (int i=0;i<h;i++) memcpy(static_cast<char *>(to)+i*stride,&part[size_t(up ? h-1-i : i)*w],w*2);
    });
}
API(void) guFbWriteRegion(int x,int y,int w,int h,const void *from,int stride) {
    if (!from || w<=0 || h<=0) return;
    directChange([&] {
        // Rows that go upwards start with the last one.
        const bool up=glide.state.lowerLeft;
        glide.writeRegion(direct.buffer[1],x,up ? glide.height-y-h : y,direct.mode,w,h,up ? -stride : stride,static_cast<const char *>(from)+(up ? (h-1)*stride : 0),!direct.bypass);
    });
}
