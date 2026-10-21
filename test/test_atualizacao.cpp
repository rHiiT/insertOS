#include "gtest/gtest.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>

#include "../src/insertLauncher/atualizacao_versoes.h"

static int cmp(const char *a, const char *b)
{
    Versao va, vb;
    EXPECT_TRUE(versao_ler(a, &va)) << a;
    EXPECT_TRUE(versao_ler(b, &vb)) << b;
    return versao_comparar(&va, &vb);
}

TEST(atualizacao, ordemDoSemver)
{
    const char *ordem[] = {"0.1.0-alpha", "0.1.0-alpha.1", "0.1.0-alpha.8", "0.1.0-alpha.10",
                           "0.1.0-alpha.beta", "0.1.0-beta", "0.1.0-beta.2", "0.1.0-beta.11",
                           "0.1.0-rc.1", "0.1.0", "0.1.1", "0.2.0-beta.1", "0.2.0", "0.10.0",
                           "1.0.0"};
    const int n = sizeof(ordem) / sizeof(ordem[0]);
    for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++) {
            int c = cmp(ordem[i], ordem[j]);
            int esperado = (i > j) - (i < j);
            EXPECT_EQ((c > 0) - (c < 0), esperado) << ordem[i] << " x " << ordem[j];
        }
}

TEST(atualizacao, vInicialEBuildNaoMudamAOrdem)
{
    EXPECT_EQ(cmp("v0.1.0-beta.2", "0.1.0-beta.2"), 0);
    EXPECT_EQ(cmp("0.1.0+abc.001", "0.1.0"), 0);
    EXPECT_LT(cmp("0.1.0-beta.2+x", "0.1.0-beta.3"), 0);
}

TEST(atualizacao, recusaVersaoMalFormada)
{
    const char *ruins[] = {"", "v", "1", "1.2", "1.2.3.4", "01.2.3", "1.02.3", "1.2.3-",
                           "1.2.3-beta..1", "1.2.3-beta.01", "1.2.3-be_ta", "1.2.3+",
                           "1.2.3 ", "x1.2.3", "-1.2.3", "1.2.3-aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"};
    Versao v;
    for (const char *r : ruins)
        EXPECT_FALSE(versao_ler(r, &v)) << "'" << r << "'";
    EXPECT_TRUE(versao_ler("1.2.3-0", &v));
    EXPECT_TRUE(versao_ler("1.2.3+007", &v));
    EXPECT_TRUE(versao_ler("V1.2.3-x-y.7", &v));
    EXPECT_EQ(v.maior, 1);
    EXPECT_STREQ(v.pre, "x-y.7");
}

static std::string temporario(const char *conteudo)
{
    char nome[] = "/tmp/insert_teste_XXXXXX";
    int fd = mkstemp(nome);
    EXPECT_GE(fd, 0);
    if (conteudo) {
        EXPECT_EQ(write(fd, conteudo, strlen(conteudo)), (ssize_t)strlen(conteudo));
    }
    close(fd);
    return nome;
}

TEST(atualizacao, canalPadraoEEstavel)
{
    EXPECT_EQ(canal_ler("/tmp/insert_nao_existe_canal"), CANAL_ESTAVEL);
    std::string f = temporario("qualquer\n");
    EXPECT_EQ(canal_ler(f.c_str()), CANAL_ESTAVEL);
    ASSERT_TRUE(canal_gravar(f.c_str(), CANAL_BETA));
    EXPECT_EQ(canal_ler(f.c_str()), CANAL_BETA);
    ASSERT_TRUE(canal_gravar(f.c_str(), CANAL_ESTAVEL));
    EXPECT_EQ(canal_ler(f.c_str()), CANAL_ESTAVEL);
    remove(f.c_str());
}

TEST(atualizacao, versaoInstaladaDoCartao)
{
    char buf[64];
    std::string f = temporario("v0.1.0-beta.2\r\n");
    EXPECT_TRUE(versao_instalada_ler(f.c_str(), buf, sizeof(buf)));
    EXPECT_STREQ(buf, "v0.1.0-beta.2");
    remove(f.c_str());
    f = temporario("lixo\n");
    EXPECT_FALSE(versao_instalada_ler(f.c_str(), buf, sizeof(buf)));
    remove(f.c_str());
    EXPECT_FALSE(versao_instalada_ler("/tmp/insert_nao_existe_versao", buf, sizeof(buf)));
}

static const char *SHA_A = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
static const char *SHA_B = "BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB";

static std::string release(const char *tag, bool pre, bool rascunho = false,
                           const char *sha = SHA_A, const char *nome_zip = NULL,
                           const char *corpo = "Notas")
{
    std::string zip = nome_zip ? nome_zip : std::string("insertOS-") + tag + ".zip";
    std::string digest = sha ? std::string("\"digest\":\"sha256:") + sha + "\"," : "";
    return std::string("{\"tag_name\":\"") + tag + "\",\"draft\":" + (rascunho ? "true" : "false") +
           ",\"prerelease\":" + (pre ? "true" : "false") + ",\"body\":\"" + corpo +
           "\",\"assets\":[{\"name\":\"outro.txt\",\"size\":1,"
           "\"browser_download_url\":\"https://x/outro.txt\"},{\"name\":\"" + zip + "\"," + digest +
           "\"size\":84000000,\"browser_download_url\":\"https://github.com/rHiiT/insertOS/releases/download/" +
           tag + "/" + zip + "\"}]}";
}

static Escolha escolher(const std::string &json, Canal canal, const char *instalada, Release *r)
{
    return atualizacao_escolher(json.c_str(), json.size(), canal, instalada, r);
}

TEST(atualizacao, estavelSoRecebeEstavelMaisNova)
{
    std::string json = "[" + release("v0.3.0-beta.1", true) + "," + release("v0.2.0", false) + "," +
                       release("v0.2.1", false) + "," + release("v0.1.0", false) + "]";
    Release r;
    ASSERT_EQ(escolher(json, CANAL_ESTAVEL, "v0.1.0", &r), ESCOLHA_DISPONIVEL);
    EXPECT_STREQ(r.tag, "v0.2.1"); // fora de ordem na lista: vale a versao, nao a posicao
    EXPECT_STREQ(r.sha256, SHA_A);
    EXPECT_EQ(r.tamanho, 84000000);
    EXPECT_STREQ(r.url, "https://github.com/rHiiT/insertOS/releases/download/v0.2.1/insertOS-v0.2.1.zip");
    EXPECT_STREQ(r.notas, "Notas");
    EXPECT_EQ(escolher(json, CANAL_ESTAVEL, "v0.2.1", &r), ESCOLHA_EM_DIA);
}

TEST(atualizacao, betaSoRecebePreLancamento)
{
    std::string json = "[" + release("v0.2.0", false) + "," + release("v0.1.0-beta.3", true, false, SHA_B) +
                       "," + release("v0.1.0-beta.2", true) + "]";
    Release r;
    ASSERT_EQ(escolher(json, CANAL_BETA, "v0.1.0-beta.2", &r), ESCOLHA_DISPONIVEL);
    EXPECT_STREQ(r.tag, "v0.1.0-beta.3");
    EXPECT_STREQ(r.sha256, "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb");
    // A estavel 0.2.0 nao vai para o Beta, mesmo sendo mais nova.
    EXPECT_EQ(escolher(json, CANAL_BETA, "v0.1.0-beta.3", &r), ESCOLHA_EM_DIA);
}

TEST(atualizacao, nuncaRebaixa)
{
    // Quem esta numa beta mais nova e volta ao Estavel nao recebe a estavel velha.
    std::string json = "[" + release("v0.1.0", false) + "]";
    Release r;
    EXPECT_EQ(escolher(json, CANAL_ESTAVEL, "v0.2.0-beta.1", &r), ESCOLHA_EM_DIA);
    EXPECT_EQ(escolher(json, CANAL_ESTAVEL, "v0.1.0", &r), ESCOLHA_EM_DIA);
    ASSERT_EQ(escolher(json, CANAL_ESTAVEL, "v0.1.0-beta.9", &r), ESCOLHA_DISPONIVEL);
    EXPECT_STREQ(r.tag, "v0.1.0");
}

TEST(atualizacao, ignoraReleaseQueNaoDaParaConferir)
{
    std::string json = "[" + release("v0.5.0", false, true) +                       // rascunho
                       "," + release("v0.4.0", false, false, NULL) +                // sem sha256
                       "," + release("v0.3.0", false, false, "abc") +               // sha256 curto
                       "," + release("v0.2.5", false, false, SHA_A, "outro.zip") +  // sem o zip
                       "," + release("v0.2.4-beta.1", false) +                      // flag e tag discordam
                       "," + release("versao-nova", false) +                        // tag fora do SemVer
                       "," + release("v0.2.0", false) + "]";
    Release r;
    ASSERT_EQ(escolher(json, CANAL_ESTAVEL, "v0.1.0", &r), ESCOLHA_DISPONIVEL);
    EXPECT_STREQ(r.tag, "v0.2.0");
}

TEST(atualizacao, erroComJsonRuimOuVersaoIlegivel)
{
    Release r;
    EXPECT_EQ(escolher("{\"message\":\"Not Found\"}", CANAL_ESTAVEL, "v0.1.0", &r), ESCOLHA_ERRO);
    EXPECT_EQ(escolher("[{", CANAL_ESTAVEL, "v0.1.0", &r), ESCOLHA_ERRO);
    EXPECT_EQ(escolher("[]", CANAL_ESTAVEL, "lixo", &r), ESCOLHA_ERRO);
    EXPECT_EQ(escolher("[]", CANAL_ESTAVEL, "v0.1.0", &r), ESCOLHA_EM_DIA);
}

TEST(atualizacao, notasCortadasSemPartirUtf8)
{
    std::string corpo;
    for (int i = 0; i < 1500; i++)
        corpo += "\xc3\xa7"; // "ç", 2 bytes: 3000 bytes no total
    std::string json = "[" + release("v0.2.0", false, false, SHA_A, NULL, corpo.c_str()) + "]";
    Release r;
    ASSERT_EQ(escolher(json, CANAL_ESTAVEL, "v0.1.0", &r), ESCOLHA_DISPONIVEL);
    size_t n = strlen(r.notas);
    EXPECT_LT(n, sizeof(r.notas));
    EXPECT_EQ(n % 2, 0u);
    EXPECT_EQ((unsigned char)r.notas[n - 2], 0xc3);
}
