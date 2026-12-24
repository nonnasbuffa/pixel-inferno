-- pixel inferno: the table for online saves.
-- how to use: supabase.com > your project > "sql editor" > paste all of this > "run". you can run it again, nothing gets lost.

create table if not exists public.saves (
  user_id    uuid        not null default auth.uid() references auth.users (id) on delete cascade,
  name       text        not null check (name ~ '^(characters[.]txt|(survival|limitless)_[A-Za-z0-9 ()_-]{1,60}[.]sav)$'),
  rev        bigint      not null default 1,      -- goes up by 1 with every change
  hash       text        not null default '' check (length(hash) <= 32),
  size       integer     not null default 0,
  data       text        not null default '' check (octet_length(data) <= 4000000),
  deleted    boolean     not null default false,
  updated_at timestamptz not null default now(),
  primary key (user_id, name)
);

-- everybody can only see and change their own saves
alter table public.saves enable row level security;
drop policy if exists "read own saves" on public.saves;
drop policy if exists "add own saves" on public.saves;
drop policy if exists "change own saves" on public.saves;
create policy "read own saves"   on public.saves for select to authenticated using ((select auth.uid()) = user_id);
create policy "add own saves"    on public.saves for insert to authenticated with check ((select auth.uid()) = user_id);
create policy "change own saves" on public.saves for update to authenticated using ((select auth.uid()) = user_id) with check ((select auth.uid()) = user_id);

revoke all on table public.saves from public, anon, authenticated;
grant select on table public.saves to authenticated;
grant insert (name, hash, size, data, deleted) on table public.saves to authenticated;
grant update (hash, size, data, deleted) on table public.saves to authenticated;

-- the server counts the changes itself, and one player can't fill the whole database
create or replace function public.saves_guard() returns trigger language plpgsql set search_path = '' as $$
declare many bigint; total bigint;
begin
  if tg_op = 'INSERT' then new.rev := 1; else new.rev := old.rev + 1; end if;
  new.updated_at := now();
  select count(*), coalesce(sum(octet_length(s.data)), 0) into many, total from public.saves s where s.user_id = new.user_id and s.name <> new.name;
  if many >= 100 or total + octet_length(new.data) > 30000000 then raise exception 'too many saves' using errcode = '22023'; end if;
  return new;
end $$;
drop trigger if exists saves_guard on public.saves;
create trigger saves_guard before insert or update on public.saves for each row execute function public.saves_guard();
revoke execute on function public.saves_guard() from public, anon, authenticated;

-- "delete account" in the game: removes the email and all online saves of the player who asks
create or replace function public.delete_my_account() returns void language sql security definer set search_path = '' as $$
  delete from auth.users where id = (select auth.uid());
$$;
revoke execute on function public.delete_my_account() from public, anon;
grant execute on function public.delete_my_account() to authenticated;
