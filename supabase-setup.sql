create table if not exists public.launcher_releases(
 id bigint generated always as identity primary key,
 version text not null unique,
 notes text default '',
 files jsonb not null default '[]',
 total_size bigint not null default 0,
 exe text default 'Adventure Of Liberty.exe',
 is_current boolean not null default false,
 created_at timestamptz not null default now());
create table if not exists public.launcher_news(
 id bigint generated always as identity primary key,
 title text not null, body text default '', url text, image_url text,
 created_at timestamptz not null default now());
alter table public.launcher_releases enable row level security;
alter table public.launcher_news enable row level security;
drop policy if exists "public read releases" on public.launcher_releases;
create policy "public read releases" on public.launcher_releases for select using(true);
drop policy if exists "public read news" on public.launcher_news;
create policy "public read news" on public.launcher_news for select using(true);
insert into storage.buckets(id,name,public) values('launcher-files','launcher-files',true)
 on conflict(id) do update set public=true;
insert into public.launcher_news(title,body,url)
 select 'Launcher AOL no ar!','O painel de atualizações do jogo PC está pronto. Novas versões chegam em tempo real pelo botão Atualizar.','https://www.adventureofliberty.com/novidades'
 where not exists(select 1 from public.launcher_news);
