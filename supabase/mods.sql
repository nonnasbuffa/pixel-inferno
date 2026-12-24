-- pixel inferno: the mods website. players send mods, and the boss (you) says yes or no.
-- 1. write your email in the line with "boss_email" (the email you use to sign in to the game)
-- 2. supabase.com > your project > "sql editor" > paste all of this > "run". you can run it again, nothing gets lost.

create temp table if not exists boss_email as select ''::text as e;
update boss_email set e = 'WRITE YOUR EMAIL HERE';

do $$ begin
  if not exists (select 1 from auth.users u, boss_email b where lower(u.email) = lower(trim(b.e))) then
    raise exception 'no account with this email. write your email in the line with boss_email. it must be the one you use to sign in to the game';
  end if;
end $$;

-- the mods that everybody can see
create table if not exists public.mods (
  folder  text primary key,
  user_id uuid not null references auth.users (id) on delete cascade,
  name    text not null, maker text not null, about text not null, version text not null,
  body    text not null,
  added   timestamptz not null default now(),
  changed timestamptz not null default now()
);
-- what players sent. only the player and the boss can see it
create table if not exists public.mod_uploads (
  folder  text primary key check (folder ~ '^[a-z0-9]([a-z0-9 _-]{0,38}[a-z0-9])?$'),
  user_id uuid not null references auth.users (id) on delete cascade,
  name    text not null, maker text not null, about text not null, version text not null,
  body    text not null check (length(body) between 10 and 20000),
  state   text not null default 'waiting' check (state in ('waiting', 'yes', 'no')),
  note    text not null default '',
  rev     uuid not null default gen_random_uuid(),  -- changes with every upload, so the boss only says yes to what they have read
  sent_at timestamptz not null default now()
);
create table if not exists public.mod_bosses (user_id uuid primary key references auth.users (id) on delete cascade);
insert into public.mod_bosses select u.id from auth.users u, boss_email b where lower(u.email) = lower(trim(b.e)) on conflict do nothing;
drop table boss_email;

create or replace function public.is_mod_boss() returns boolean language sql stable security definer set search_path = '' as $$
  select exists (select 1 from public.mod_bosses where user_id = (select auth.uid()));
$$;

alter table public.mods enable row level security;
alter table public.mod_uploads enable row level security;
alter table public.mod_bosses enable row level security;
drop policy if exists "everybody sees mods" on public.mods;
drop policy if exists "see own uploads" on public.mod_uploads;
create policy "everybody sees mods" on public.mods for select to anon, authenticated using (true);
create policy "see own uploads" on public.mod_uploads for select to authenticated using ((select auth.uid()) = user_id or (select public.is_mod_boss()));

-- nobody can write into the tables. everything goes through the functions below
revoke all on table public.mods, public.mod_uploads, public.mod_bosses from public, anon, authenticated;
grant select (folder, name, maker, about, version, body, added, changed) on table public.mods to anon, authenticated;
grant select (folder, name, maker, about, version, body, state, note, rev, sent_at) on table public.mod_uploads to authenticated;

-- reads "name = ..." from the top of a mod, the same way the game does it
create or replace function public.mod_word(body text, k text, most int) returns text language sql immutable set search_path = '' as $$
  select coalesce((
    select trim(left(trim(lower(substr(l, strpos(l, '=') + 1))), most))
    from (select split_part(replace(replace(x, chr(13), ''), chr(9), ''), '#', 1) as l, n from regexp_split_to_table(body, chr(10)) with ordinality as t(x, n)) q
    where strpos(l, '=') > 0 and trim(lower(split_part(l, '=', 1))) = k
      and n < coalesce((select min(n2) from regexp_split_to_table(body, chr(10)) with ordinality as t2(x2, n2) where ltrim(x2, ' ' || chr(9)) like '[%'), 1000000)
    order by n limit 1), '');
$$;

create or replace function public.send_mod(p_folder text, p_body text) returns void language plpgsql security definer set search_path = '' as $$
declare me uuid := auth.uid(); old public.mod_uploads; many int; waiting int; nm text;
begin
  if me is null then raise exception 'sign in first'; end if;
  perform pg_advisory_xact_lock(hashtext(me::text));  -- one upload at a time for each player, so the limits below always count
  if p_folder is null or p_folder !~ '^[a-z0-9]([a-z0-9 _-]{0,38}[a-z0-9])?$' then raise exception 'the name can only have a-z, 0-9, spaces, - and _ (at most 40)'; end if;
  if p_folder = any (array['banana party','candy world','super speed','hard mode','neon night','weapon pack one','golden age','draw your own skin']) then raise exception 'this name is taken'; end if;
  if p_body is null or length(p_body) < 10 or length(p_body) > 20000 then raise exception 'the mod is too short or too long'; end if;
  if p_body !~ '^[\t\n\r -~]*$' then raise exception 'only normal letters and signs are allowed in a mod'; end if;
  nm := public.mod_word(p_body, 'name', 40);
  if nm = '' then raise exception 'the mod needs a line with: name = ...'; end if;
  if p_body !~ '(^|\n)[ \t]*\[' then raise exception 'the mod does not change anything'; end if;
  select * into old from public.mod_uploads where folder = p_folder;
  if found and old.user_id <> me then raise exception 'this name is taken'; end if;
  select count(*), count(*) filter (where state = 'waiting') into many, waiting from public.mod_uploads where user_id = me and folder <> p_folder;
  if many >= 30 then raise exception 'you have too many mods. delete one first'; end if;
  if waiting >= 5 then raise exception 'you already have 5 mods that wait for a yes'; end if;
  insert into public.mod_uploads as u (folder, user_id, name, maker, about, version, body)
    values (p_folder, me, nm, public.mod_word(p_body, 'by', 24), public.mod_word(p_body, 'about', 90), public.mod_word(p_body, 'version', 12), p_body)
  on conflict (folder) do update set name = excluded.name, maker = excluded.maker, about = excluded.about, version = excluded.version, body = excluded.body,
    state = 'waiting', note = '', rev = gen_random_uuid(), sent_at = now() where u.user_id = me;
  if not found then raise exception 'this name is taken'; end if;
end $$;

-- the boss says yes or no. a yes puts exactly this text online
create or replace function public.judge_mod(p_folder text, p_rev uuid, p_yes boolean, p_note text) returns void language plpgsql security definer set search_path = '' as $$
declare u public.mod_uploads;
begin
  if not public.is_mod_boss() then raise exception 'only the boss can do this'; end if;
  if p_yes is null then raise exception 'yes or no?'; end if;
  update public.mod_uploads set state = case when p_yes then 'yes' else 'no' end, note = left(coalesce(p_note, ''), 200) where folder = p_folder and rev = p_rev returning * into u;
  if not found then raise exception 'this mod has changed. load the page again'; end if;
  if p_yes then
    insert into public.mods as m (folder, user_id, name, maker, about, version, body) values (u.folder, u.user_id, u.name, u.maker, u.about, u.version, u.body)
    on conflict (folder) do update set user_id = excluded.user_id, name = excluded.name, maker = excluded.maker, about = excluded.about, version = excluded.version, body = excluded.body, changed = now();
  end if;
end $$;

-- a player can take away their own mods, the boss all of them
create or replace function public.remove_mod(p_folder text) returns void language plpgsql security definer set search_path = '' as $$
declare boss boolean := public.is_mod_boss(); me uuid := auth.uid();
begin
  if me is null then raise exception 'sign in first'; end if;
  delete from public.mods where folder = p_folder and (boss or user_id = me);
  delete from public.mod_uploads where folder = p_folder and (boss or user_id = me);
end $$;

revoke execute on function public.is_mod_boss(), public.mod_word(text, text, int), public.send_mod(text, text), public.judge_mod(text, uuid, boolean, text), public.remove_mod(text) from public, anon, authenticated;
grant execute on function public.is_mod_boss(), public.send_mod(text, text), public.judge_mod(text, uuid, boolean, text), public.remove_mod(text) to authenticated;
