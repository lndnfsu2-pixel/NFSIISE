// dupshot <out.bmp> [x y w h]: captures the primary monitor with DXGI Desktop Duplication (works for
// full-screen OpenGL/D3D games where GDI CopyFromScreen returns a stale picture). Writes a 24-bit BMP.
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: dupshot out.bmp [x y w h]\n"); return 2; }
    SetProcessDPIAware();
    ID3D11Device *dev = nullptr; ID3D11DeviceContext *ctx = nullptr;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx)))
        { fprintf(stderr, "D3D11CreateDevice failed\n"); return 1; }
    IDXGIDevice *dxgiDev = nullptr; dev->QueryInterface(__uuidof(IDXGIDevice), (void **)&dxgiDev);
    IDXGIAdapter *adapter = nullptr; dxgiDev->GetAdapter(&adapter);
    IDXGIOutput *output = nullptr;
    if (FAILED(adapter->EnumOutputs(0, &output))) { fprintf(stderr, "no output\n"); return 1; }
    IDXGIOutput1 *output1 = nullptr; output->QueryInterface(__uuidof(IDXGIOutput1), (void **)&output1);
    IDXGIOutputDuplication *dup = nullptr;
    HRESULT hr = output1->DuplicateOutput(dev, &dup);
    if (FAILED(hr)) { fprintf(stderr, "DuplicateOutput failed 0x%lx\n", (unsigned long)hr); return 1; }
    // burst: dupshot prefix x y w h count -> prefix_000.bmp ... (one file per new desktop frame)
    const int burst = argc >= 7 ? atoi(argv[6]) : 1;
    for (int shot = 0; shot < burst; ++shot)
    {
    IDXGIResource *res = nullptr; DXGI_OUTDUPL_FRAME_INFO info;
    // the first frames can be empty: retry until a frame with an image arrives
    for (int i = 0; i < 20; ++i)
    {
        hr = dup->AcquireNextFrame(500, &info, &res);
        // the first acquisition always holds the whole desktop; later ones must be new frames
        if (SUCCEEDED(hr) && (shot == 0 || info.LastPresentTime.QuadPart != 0)) break;
        if (SUCCEEDED(hr)) { res->Release(); res = nullptr; dup->ReleaseFrame(); }
    }
    if (!res) { fprintf(stderr, "AcquireNextFrame failed 0x%lx\n", (unsigned long)hr); return 1; }
    char name[MAX_PATH];
    if (burst > 1) snprintf(name, sizeof(name), "%s_%03d.bmp", argv[1], shot);
    else snprintf(name, sizeof(name), "%s", argv[1]);
    ID3D11Texture2D *tex = nullptr; res->QueryInterface(__uuidof(ID3D11Texture2D), (void **)&tex);
    D3D11_TEXTURE2D_DESC d; tex->GetDesc(&d);
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
    ID3D11Texture2D *staging = nullptr; dev->CreateTexture2D(&d, nullptr, &staging);
    ctx->CopyResource(staging, tex);
    D3D11_MAPPED_SUBRESOURCE m; ctx->Map(staging, 0, D3D11_MAP_READ, 0, &m);
    int x = 0, y = 0, w = (int)d.Width, h = (int)d.Height;
    if (argc >= 6) { x = atoi(argv[2]); y = atoi(argv[3]); w = atoi(argv[4]); h = atoi(argv[5]); }
    if (x < 0) x = 0; if (y < 0) y = 0;
    if (x + w > (int)d.Width) w = (int)d.Width - x; if (y + h > (int)d.Height) h = (int)d.Height - y;
    const int stride = (w * 3 + 3) & ~3;
    BITMAPFILEHEADER bf = {}; BITMAPINFOHEADER bi = {};
    bi.biSize = sizeof(bi); bi.biWidth = w; bi.biHeight = h; bi.biPlanes = 1; bi.biBitCount = 24; bi.biSizeImage = stride * h;
    bf.bfType = 0x4D42; bf.bfOffBits = sizeof(bf) + sizeof(bi); bf.bfSize = bf.bfOffBits + bi.biSizeImage;
    FILE *f = fopen(name, "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", name); return 1; }
    fwrite(&bf, sizeof(bf), 1, f); fwrite(&bi, sizeof(bi), 1, f);
    unsigned char *row = (unsigned char *)calloc(1, stride);
    for (int r = h - 1; r >= 0; --r)   // bottom-up
    {
        const unsigned char *src = (const unsigned char *)m.pData + (size_t)(y + r) * m.RowPitch + (size_t)x * 4;   // BGRA
        for (int c = 0; c < w; ++c) { row[c * 3] = src[c * 4]; row[c * 3 + 1] = src[c * 4 + 1]; row[c * 3 + 2] = src[c * 4 + 2]; }
        fwrite(row, stride, 1, f);
    }
    fclose(f);
    free(row);
    ctx->Unmap(staging, 0);
    staging->Release(); tex->Release(); res->Release();
    dup->ReleaseFrame();
    if (burst == 1) printf("ok %dx%d of %ux%u -> %s\n", w, h, d.Width, d.Height, name);
    }
    if (burst > 1) printf("ok %d frames -> %s_NNN.bmp\n", burst, argv[1]);
    return 0;
}
