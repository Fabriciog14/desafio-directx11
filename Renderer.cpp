#include "Renderer.h"

#include <d3d11.h>
#include <d3dcompiler.h>
#include <DirectXMath.h>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")

using namespace DirectX;

IDXGISwapChain* swapChain = nullptr;
ID3D11Device* device = nullptr;
ID3D11DeviceContext* deviceContext = nullptr;
ID3D11RenderTargetView* renderTargetView = nullptr;
ID3D11DepthStencilView* depthStencilView = nullptr;

ID3D11Buffer* vertexBuffer = nullptr;
ID3D11Buffer* indexBuffer = nullptr;
ID3D11Buffer* constantBuffer = nullptr;

ID3D11VertexShader* vertexShader = nullptr;
ID3D11PixelShader* pixelShader = nullptr;
ID3D11InputLayout* inputLayout = nullptr;

ID3D11Texture2D* texture = nullptr;
ID3D11ShaderResourceView* textureView = nullptr;
ID3D11SamplerState* samplerState = nullptr;

float angle = 0.0f;

struct Vertex
{
    float x, y, z;
    float nx, ny, nz;
    float u, v;
};

struct ConstantBuffer
{
    XMMATRIX worldViewProjection;
    XMMATRIX world;
    XMFLOAT4 lightDirection;
};

const char* shaderCode = R"(
Texture2D myTexture : register(t0);
SamplerState mySampler : register(s0);

cbuffer ConstantBuffer : register(b0)
{
    matrix worldViewProjection;
    matrix world;
    float4 lightDirection;
};

struct VS_INPUT
{
    float3 position : POSITION;
    float3 normal : NORMAL;
    float2 texCoord : TEXCOORD;
};

struct PS_INPUT
{
    float4 position : SV_POSITION;
    float3 normal : NORMAL;
    float2 texCoord : TEXCOORD;
};

PS_INPUT VSMain(VS_INPUT input)
{
    PS_INPUT output;
    output.position = mul(float4(input.position, 1.0f), worldViewProjection);
    output.normal = mul(float4(input.normal, 0.0f), world).xyz;
    output.texCoord = input.texCoord;
    return output;
}

float4 PSMain(PS_INPUT input) : SV_TARGET
{
    float3 normal = normalize(input.normal);
    float3 light = normalize(-lightDirection.xyz);

    float brightness = saturate(dot(normal, light));
    brightness = brightness * 0.8f + 0.2f;

    float4 texColor = myTexture.Sample(mySampler, input.texCoord);
    return texColor * brightness;
}
)";

LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    if (uMsg == WM_DESTROY)
    {
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

bool InitDirectX(HWND hwnd)
{
    DXGI_SWAP_CHAIN_DESC scd = {};
    scd.BufferCount = 1;
    scd.BufferDesc.Width = 1280;
    scd.BufferDesc.Height = 720;
    scd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.OutputWindow = hwnd;
    scd.SampleDesc.Count = 1;
    scd.Windowed = TRUE;

    HRESULT result = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION,
        &scd, &swapChain, &device, nullptr, &deviceContext
    );

    if (FAILED(result))
    {
        MessageBox(hwnd, L"Erro ao inicializar DirectX 11", L"Erro", MB_OK);
        return false;
    }

    ID3D11Texture2D* backBuffer = nullptr;
    swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&backBuffer);
    device->CreateRenderTargetView(backBuffer, nullptr, &renderTargetView);
    backBuffer->Release();

    D3D11_TEXTURE2D_DESC depthDesc = {};
    depthDesc.Width = 1280;
    depthDesc.Height = 720;
    depthDesc.MipLevels = 1;
    depthDesc.ArraySize = 1;
    depthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    depthDesc.SampleDesc.Count = 1;
    depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;

    ID3D11Texture2D* depthBuffer = nullptr;
    device->CreateTexture2D(&depthDesc, nullptr, &depthBuffer);
    device->CreateDepthStencilView(depthBuffer, nullptr, &depthStencilView);
    depthBuffer->Release();

    deviceContext->OMSetRenderTargets(1, &renderTargetView, depthStencilView);

    D3D11_VIEWPORT viewport = {};
    viewport.Width = 1280.0f;
    viewport.Height = 720.0f;
    viewport.MinDepth = 0.0f;
    viewport.MaxDepth = 1.0f;

    deviceContext->RSSetViewports(1, &viewport);

    return true;
}

bool InitTexture()
{
    const int width = 64;
    const int height = 64;
    unsigned int pixels[width * height];

    for (int y = 0; y < height; y++)
    {
        for (int x = 0; x < width; x++)
        {
            bool checker = ((x / 8) + (y / 8)) % 2 == 0;
            pixels[y * width + x] = checker ? 0xFFFFAA00 : 0xFF202020;
        }
    }

    D3D11_TEXTURE2D_DESC texDesc = {};
    texDesc.Width = width;
    texDesc.Height = height;
    texDesc.MipLevels = 1;
    texDesc.ArraySize = 1;
    texDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    texDesc.SampleDesc.Count = 1;
    texDesc.Usage = D3D11_USAGE_DEFAULT;
    texDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA texData = {};
    texData.pSysMem = pixels;
    texData.SysMemPitch = width * sizeof(unsigned int);

    if (FAILED(device->CreateTexture2D(&texDesc, &texData, &texture)))
        return false;

    if (FAILED(device->CreateShaderResourceView(texture, nullptr, &textureView)))
        return false;

    D3D11_SAMPLER_DESC sampDesc = {};
    sampDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    sampDesc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    sampDesc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
    sampDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;

    if (FAILED(device->CreateSamplerState(&sampDesc, &samplerState)))
        return false;

    return true;
}

bool InitCube()
{
    Vertex vertices[] =
    {
        { -1,-1,-1,  0, 0,-1, 0,1 }, { -1, 1,-1,  0, 0,-1, 0,0 }, {  1, 1,-1,  0, 0,-1, 1,0 }, {  1,-1,-1,  0, 0,-1, 1,1 },
        { -1,-1, 1,  0, 0, 1, 0,1 }, {  1,-1, 1,  0, 0, 1, 1,1 }, {  1, 1, 1,  0, 0, 1, 1,0 }, { -1, 1, 1,  0, 0, 1, 0,0 },

        { -1,-1,-1, -1, 0, 0, 0,1 }, { -1,-1, 1, -1, 0, 0, 1,1 }, { -1, 1, 1, -1, 0, 0, 1,0 }, { -1, 1,-1, -1, 0, 0, 0,0 },
        {  1,-1,-1,  1, 0, 0, 0,1 }, {  1, 1,-1,  1, 0, 0, 0,0 }, {  1, 1, 1,  1, 0, 0, 1,0 }, {  1,-1, 1,  1, 0, 0, 1,1 },

        { -1, 1,-1,  0, 1, 0, 0,1 }, { -1, 1, 1,  0, 1, 0, 0,0 }, {  1, 1, 1,  0, 1, 0, 1,0 }, {  1, 1,-1,  0, 1, 0, 1,1 },
        { -1,-1,-1,  0,-1, 0, 0,1 }, {  1,-1,-1,  0,-1, 0, 1,1 }, {  1,-1, 1,  0,-1, 0, 1,0 }, { -1,-1, 1,  0,-1, 0, 0,0 }
    };

    unsigned int indices[] =
    {
        0,1,2, 0,2,3,
        4,5,6, 4,6,7,
        8,9,10, 8,10,11,
        12,13,14, 12,14,15,
        16,17,18, 16,18,19,
        20,21,22, 20,22,23
    };

    D3D11_BUFFER_DESC vertexDesc = {};
    vertexDesc.Usage = D3D11_USAGE_DEFAULT;
    vertexDesc.ByteWidth = sizeof(vertices);
    vertexDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;

    D3D11_SUBRESOURCE_DATA vertexData = {};
    vertexData.pSysMem = vertices;

    if (FAILED(device->CreateBuffer(&vertexDesc, &vertexData, &vertexBuffer)))
        return false;

    D3D11_BUFFER_DESC indexDesc = {};
    indexDesc.Usage = D3D11_USAGE_DEFAULT;
    indexDesc.ByteWidth = sizeof(indices);
    indexDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;

    D3D11_SUBRESOURCE_DATA indexData = {};
    indexData.pSysMem = indices;

    if (FAILED(device->CreateBuffer(&indexDesc, &indexData, &indexBuffer)))
        return false;

    D3D11_BUFFER_DESC cbDesc = {};
    cbDesc.Usage = D3D11_USAGE_DEFAULT;
    cbDesc.ByteWidth = sizeof(ConstantBuffer);
    cbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;

    if (FAILED(device->CreateBuffer(&cbDesc, nullptr, &constantBuffer)))
        return false;

    ID3DBlob* vsBlob = nullptr;
    ID3DBlob* psBlob = nullptr;

    if (FAILED(D3DCompile(shaderCode, strlen(shaderCode), nullptr, nullptr, nullptr,
        "VSMain", "vs_5_0", 0, 0, &vsBlob, nullptr)))
        return false;

    if (FAILED(D3DCompile(shaderCode, strlen(shaderCode), nullptr, nullptr, nullptr,
        "PSMain", "ps_5_0", 0, 0, &psBlob, nullptr)))
        return false;

    device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &vertexShader);
    device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &pixelShader);

    D3D11_INPUT_ELEMENT_DESC layout[] =
    {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 }
    };

    device->CreateInputLayout(layout, 3, vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), &inputLayout);

    vsBlob->Release();
    psBlob->Release();

    return true;
}

void Render()
{
    float backgroundColor[4] = { 0.1f, 0.2f, 0.5f, 1.0f };

    deviceContext->ClearRenderTargetView(renderTargetView, backgroundColor);
    deviceContext->ClearDepthStencilView(depthStencilView, D3D11_CLEAR_DEPTH, 1.0f, 0);

    angle += 0.01f;

    XMMATRIX world = XMMatrixRotationY(angle) * XMMatrixRotationX(angle * 0.5f);

    XMVECTOR eye = XMVectorSet(0.0f, 0.0f, -6.0f, 0.0f);
    XMVECTOR target = XMVectorSet(0.0f, 0.0f, 0.0f, 0.0f);
    XMVECTOR up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

    XMMATRIX view = XMMatrixLookAtLH(eye, target, up);
    XMMATRIX projection = XMMatrixPerspectiveFovLH(XM_PIDIV4, 1280.0f / 720.0f, 0.1f, 100.0f);

    ConstantBuffer cb;
    cb.worldViewProjection = XMMatrixTranspose(world * view * projection);
    cb.world = XMMatrixTranspose(world);
    cb.lightDirection = XMFLOAT4(-0.5f, -1.0f, 0.5f, 0.0f);

    deviceContext->UpdateSubresource(constantBuffer, 0, nullptr, &cb, 0, 0);

    UINT stride = sizeof(Vertex);
    UINT offset = 0;

    deviceContext->IASetInputLayout(inputLayout);
    deviceContext->IASetVertexBuffers(0, 1, &vertexBuffer, &stride, &offset);
    deviceContext->IASetIndexBuffer(indexBuffer, DXGI_FORMAT_R32_UINT, 0);
    deviceContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    deviceContext->VSSetShader(vertexShader, nullptr, 0);
    deviceContext->VSSetConstantBuffers(0, 1, &constantBuffer);

    deviceContext->PSSetShader(pixelShader, nullptr, 0);
    deviceContext->PSSetConstantBuffers(0, 1, &constantBuffer);
    deviceContext->PSSetShaderResources(0, 1, &textureView);
    deviceContext->PSSetSamplers(0, 1, &samplerState);

    deviceContext->DrawIndexed(36, 0, 0);

    swapChain->Present(1, 0);
}

void CleanDirectX()
{
    if (samplerState) samplerState->Release();
    if (textureView) textureView->Release();
    if (texture) texture->Release();

    if (inputLayout) inputLayout->Release();
    if (pixelShader) pixelShader->Release();
    if (vertexShader) vertexShader->Release();

    if (constantBuffer) constantBuffer->Release();
    if (indexBuffer) indexBuffer->Release();
    if (vertexBuffer) vertexBuffer->Release();

    if (depthStencilView) depthStencilView->Release();
    if (renderTargetView) renderTargetView->Release();
    if (swapChain) swapChain->Release();
    if (deviceContext) deviceContext->Release();
    if (device) device->Release();
}